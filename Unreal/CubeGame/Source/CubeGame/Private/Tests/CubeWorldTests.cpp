// CubeWorldTests.cpp — automation tests of the deterministic generation core.
// Run with: UnrealEditor-Cmd.exe CubeGame.uproject -ExecCmds="Automation RunTests CubeGame.World; Quit" -unattended -nullrhi
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "CubeChunkMesher.h"
#include "CubeColumn.h"
#include "CubeNoise.h"
#include "CubeRandom.h"
#include "CubeTerrainGenerator.h"
#include "CubeVoxel.h"
#include "CubeWorldLayout.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCubeVoxelFormatTest, "CubeGame.World.VoxelFormat",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCubeVoxelFormatTest::RunTest(const FString& Parameters)
{
	// The block format is the existing CubeGame format: RGB low bytes, material/flags in the high byte.
	const uint32 Grass = CubeVoxel::Pack(12, 200, 31, static_cast<int32>(CubeVoxel::EMaterial::Grass) | CubeVoxel::SurfaceFlag);
	TestEqual(TEXT("red"), CubeVoxel::R(Grass), 12);
	TestEqual(TEXT("green"), CubeVoxel::G(Grass), 200);
	TestEqual(TEXT("blue"), CubeVoxel::B(Grass), 31);
	TestEqual(TEXT("material"), CubeVoxel::Material(Grass), static_cast<int32>(CubeVoxel::EMaterial::Grass));
	TestTrue(TEXT("surface flag"), (CubeVoxel::Flags(Grass) & CubeVoxel::SurfaceFlag) != 0);
	TestTrue(TEXT("grass is solid"), CubeVoxel::IsSolid(Grass));

	TestEqual(TEXT("default solid colour"), CubeVoxel::R(CubeVoxel::DefaultSolid), 200);
	TestEqual(TEXT("default solid material"), CubeVoxel::Material(CubeVoxel::DefaultSolid), 1);
	TestTrue(TEXT("water is not solid"), !CubeVoxel::IsSolid(CubeVoxel::Water));
	TestTrue(TEXT("water material"), CubeVoxel::IsWater(CubeVoxel::Water));
	TestEqual(TEXT("water r"), CubeVoxel::R(CubeVoxel::Water), 255);
	TestEqual(TEXT("water flags"), CubeVoxel::Flags(CubeVoxel::Water), 0x82);
	TestTrue(TEXT("air is not solid"), !CubeVoxel::IsSolid(CubeVoxel::Air));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCubeColumnSemanticsTest, "CubeGame.World.ColumnSemantics",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCubeColumnSemanticsTest::RunTest(const FString& Parameters)
{
	FCubeColumn Column;
	const uint32 Surface = CubeVoxel::Pack(90, 140, 60, 4 | CubeVoxel::SurfaceFlag);
	const uint32 SurfaceBand = CubeVoxel::Pack(80, 120, 55, 6);
	Column.Reset(20, Surface, SurfaceBand);

	// The column stores a two-voxel surface band: index 0 at Bottom (the surface start), index 1 one voxel above it.
	TestEqual(TEXT("surface read"), Column.Read(20), Surface);
	TestEqual(TEXT("surface band read"), Column.Read(21), SurfaceBand);
	TestEqual(TEXT("below the stored range is default solid"), Column.Read(19), CubeVoxel::DefaultSolid);
	TestEqual(TEXT("above the stored range is air"), Column.Read(22), CubeVoxel::Air);
	TestEqual(TEXT("top solid"), Column.TopSolid(), 21);

	FCubeColumn SubSea;
	SubSea.Reset(-4, CubeVoxel::Pack(1, 2, 3, 2), CubeVoxel::DefaultSolid);
	TestTrue(TEXT("implicit water above a sub-sea column"), CubeVoxel::IsWater(SubSea.Read(-1)));
	TestEqual(TEXT("air above the water level"), SubSea.Read(3), CubeVoxel::Air);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCubeSeedDeterminismTest, "CubeGame.World.SeedDeterminism",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCubeSeedDeterminismTest::RunTest(const FString& Parameters)
{
	const FCubeSeedTable A(20261125u);
	const FCubeSeedTable B(20261125u);
	const FCubeSeedTable C(20261126u);

	TestEqual(TEXT("same master seed → same world seed"), A.GetWorldSeed(), B.GetWorldSeed());
	TestTrue(TEXT("different master seed → different world seed"), A.GetWorldSeed() != C.GetWorldSeed());

	bool bAllSlotsEqual = true;
	for (int32 Offset = FCubeSeedTable::FirstOffset; Offset <= FCubeSeedTable::LastOffset; Offset += 4)
	{
		bAllSlotsEqual &= A.At(Offset) == B.At(Offset);
	}
	TestTrue(TEXT("seed table reproducible"), bAllSlotsEqual);

	const float NoiseA = CubeNoise::Sample(12.5, 44.25);
	const float NoiseB = CubeNoise::Sample(12.5, 44.25);
	TestEqual(TEXT("noise deterministic"), NoiseA, NoiseB);
	TestTrue(TEXT("noise in range"), NoiseA >= -1.0f && NoiseA <= 1.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCubeTerrainReproducibilityTest, "CubeGame.World.TerrainReproducibility",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCubeTerrainReproducibilityTest::RunTest(const FString& Parameters)
{
	const FCubeTerrainGenerator GeneratorA(20261125);
	const FCubeTerrainGenerator GeneratorB(20261125);
	const FCubeTerrainGenerator GeneratorC(20261126);

	const int32 ChunkX = CubeWorldLayout::FloorDiv(CubeWorldLayout::StartVoxel, CubeWorldLayout::ChunkSize) + 2;
	const int32 ChunkZ = CubeWorldLayout::FloorDiv(CubeWorldLayout::StartVoxel, CubeWorldLayout::ChunkSize) - 3;

	FCubeChunkMeshData First;
	FCubeChunkMeshData Second;
	FCubeChunkMeshData Other;
	TestTrue(TEXT("chunk A built"), FCubeChunkMesher::Build(GeneratorA, ChunkX, ChunkZ, First));
	TestTrue(TEXT("chunk B built"), FCubeChunkMesher::Build(GeneratorB, ChunkX, ChunkZ, Second));
	TestTrue(TEXT("chunk C built"), FCubeChunkMesher::Build(GeneratorC, ChunkX, ChunkZ, Other));

	TestTrue(TEXT("generated geometry"), First.NumQuads() > 0);
	TestEqual(TEXT("same seed → same voxel field"), First.VoxelHash, Second.VoxelHash);
	TestEqual(TEXT("same seed → same vertex count"), First.NumVertices(), Second.NumVertices());
	TestEqual(TEXT("same seed → same triangles"), First.Opaque.Triangles.Num(), Second.Opaque.Triangles.Num());
	TestTrue(TEXT("different seed → different world"), First.VoxelHash != Other.VoxelHash);

	TestEqual(TEXT("terrain hash reproducible"), GeneratorA.ComputeTerrainHash(CubeWorldLayout::StartVoxel - 400, CubeWorldLayout::StartVoxel + 250, 32),
		GeneratorB.ComputeTerrainHash(CubeWorldLayout::StartVoxel - 400, CubeWorldLayout::StartVoxel + 250, 32));

	// Relief is checked over a strip of columns (a single 16×16-voxel chunk can legitimately be a flat plain).
	int32 StripMin = MAX_int32;
	int32 StripMax = MIN_int32;
	for (int32 Index = 0; Index < 96; ++Index)
	{
		const int32 Surface = GeneratorA.SurfaceHeight(CubeWorldLayout::StartVoxel + Index * 23, CubeWorldLayout::StartVoxel - Index * 17);
		StripMin = FMath::Min(StripMin, Surface);
		StripMax = FMath::Max(StripMax, Surface);
	}
	TestTrue(TEXT("terrain has relief over a 2 km strip"), StripMax - StripMin > 5);
	UE_LOG(LogTemp, Display, TEXT("CUBE_TEST_RELIEF min=%d max=%d range=%d"), StripMin, StripMax, StripMax - StripMin);
	TestTrue(TEXT("chunk vertical band is bounded"), First.VoxelMaxY > First.VoxelMinY);
	UE_LOG(LogTemp, Display, TEXT("CUBE_TEST chunk=(%d,%d) quads=%d verts=%d caves=%d surface=[%d..%d] hash=%016llX"),
		ChunkX, ChunkZ, First.NumQuads(), First.NumVertices(), First.OpenCaves, First.MinSurface, First.MaxSurface,
		static_cast<uint64>(First.VoxelHash));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
