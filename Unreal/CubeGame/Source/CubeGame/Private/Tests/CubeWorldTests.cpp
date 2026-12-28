// CubeWorldTests.cpp — automation tests of the deterministic generation core.
// Run with: UnrealEditor-Cmd.exe CubeGame.uproject -ExecCmds="Automation RunTests CubeGame.World; Quit" -unattended -nullrhi
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "CubeChunkMesher.h"
#include "CubeChunkActor.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "CubeMeadow.h"
#include "CubeHorizon.h"
#include "CubeColumn.h"
#include "CubeNoise.h"
#include "CubeRandom.h"
#include "CubeTerrainGenerator.h"
#include "CubeVoxel.h"
#include "CubeWorldLayout.h"

#if WITH_EDITOR
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCubeMaterialEdgeTest, "CubeGame.World.MeadowMaterials",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCubeMaterialEdgeTest::RunTest(const FString& Parameters)
{
	using M = CubeVoxel::EMaterial;
	using G = FCubeChunkMesher::EGrid;
	constexpr int32 Start = CubeWorldLayout::StartVoxel, Seed = 20261125;
	const FCubeTerrainGenerator Terrain(Seed, 10, false, true);
	FCubeColumn Native;
	Native.SurfaceWord = CubeVoxel::Pack(80, 85, 100, int32(M::Stone));
	auto Sample = [&](float Exposure, float Height)
	{
		uint32 Top, Band;
		Terrain.ComputeFineWords(Native, Start*10, Start*10, 2.f, Top, Band, FVector3f(Exposure,0,0), Height);
		return Top;
	};
	TestEqual(TEXT("steep turf never inherits rock colour"), Sample(.53f, 35), Sample(0, 35));
	TestEqual(TEXT("no strata across elevations"), Sample(.55f, 35), Sample(1, 142.6f));
	TestEqual(TEXT("grass"), CubeVoxel::Material(Sample(.53f, 35)), int32(M::Grass));
	TestEqual(TEXT("stone"), CubeVoxel::Material(Sample(.55f, 35)), int32(M::Stone));
	TestEqual(TEXT("shore"), CubeVoxel::Material(Sample(.9f, -.7f)), int32(M::Shore));
	TestEqual(TEXT("bed"), CubeVoxel::Material(Sample(.9f, -2)), int32(M::LakeBed));
	int32 Exposed = 0, Raised = 0, Count = 0;
	for (int32 X = -512; X < 512; X += 4)
	for (int32 Y = -512; Y < 512; Y += 4)
	{
		FVector3f Site;
		Terrain.ReliefBase(Start+X, Start+Y, 140, 0, &Site);
		Exposed += Site.X >= FCubeTerrainGenerator::StoneExposure;
		Raised += Site.X > 0;
		++Count;
	}
	UE_LOG(LogTemp, Display, TEXT("CUBE_EXPOSURE samples=%d raised=%d stone=%d"), Count, Raised, Exposed);
	TestTrue(TEXT("rare outcrops in inland sample"), Exposed > 0 && Exposed < Count*.02 && Raised < Count*.04);
	FCubeChunkMeshData Field;
	if (!FCubeChunkMesher::Build(Terrain, (Start-352)/16, (Start+416)/16, Field, nullptr, true, G::MeadowBase)) return false;
	CubeMeadow::Prepare(Field, Seed);
	CubeMeadow::FBatch Again;
	TArray<FTransform> Trees;
	CubeMeadow::Scatter(Again, Field, Seed, 0, Trees);
	int32 Stems = 0, Kinds = 0;
	bool bStable = true;
	for (int32 Id = 0; Id < CubeMeadow::FBatch::WheatCount; ++Id)
	{
		const auto& Group = Field.Plants->Wheat[Id];
		Stems += Group.Num();
		Kinds += !Group.IsEmpty();
		bStable &= Group.Num() == Again.Wheat[Id].Num();
		for (int32 I = 0; I < Group.Num(); ++I)
		{
			const FVector P = Group[I].GetTranslation();
			const FVector3f Site = Field.Site(P.X*.01, P.Y*.01);
			bStable &= Site.X <= .02f && Site.Y <= .26f && Site.Z <= .4f && P.Z > 160;
			bStable &= Again.Wheat[Id].IsValidIndex(I) && Again.Wheat[Id][I].Equals(Group[I]);
		}
	}
	TestTrue(TEXT("repeatable wheat in open dry ground"), bStable && Kinds == CubeMeadow::FBatch::WheatCount);
	UE_LOG(LogTemp, Display, TEXT("CUBE_FIELD kinds=%d stems=%d"), Kinds, Stems);
	for (G Grid : {G::DetailTile, G::MeadowBase, G::Horizon})
	{
		const bool bFine = Grid == G::DetailTile;
		const int32 N = bFine ? 4 : 16;
		const FCubeTerrainGenerator Gen(Seed, bFine ? 50 : Grid == G::Horizon ? 2 : 10, false, true);
		FCubeChunkMeshData Data;
		if (!FCubeChunkMesher::Build(Gen, (Start-432)/N, (Start+416)/N, Data, nullptr, true, Grid)) return false;
		int32 Mixed = 0, Green = 0, Brown = 0;
		auto Check = [&](const FCubeMeshSectionData& Tile)
		{
			for (int32 I = 0; I < Tile.Triangles.Num(); I += 3)
			{
				int32 Turf = 0;
				for (int32 J = 0; J < 3; ++J)
				{
					const FColor C = Tile.Colors[Tile.Triangles[I+J]];
					Turf += C.G > C.R;
				}
				Mixed += Turf != 0 && Turf != 3;
				Green += Turf == 3;
				Brown += Turf == 0;
			}
		};
		if (bFine) Check(Data.Opaque);
		else for (const auto& Tile : Data.GroundTiles) Check(Tile);
		UE_LOG(LogTemp, Display, TEXT("CUBE_EDGE sub=%d turf=%d other=%d mixed=%d"), Gen.GetSubdiv(), Green, Brown, Mixed);
		TestTrue(TEXT("both palettes present, no cross-material triangles"), Green && Brown && !Mixed);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCubeMeadowTransitionTest, "CubeGame.World.MeadowTransitions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCubeMeadowTransitionTest::RunTest(const FString& Parameters)
{
	using ELayer = ECubeDistanceLayer;
	bool bCovered = true;
	for (const double Scale : {.5, .82, 1.})
	{
		int32 PrevTufts = 0, PrevCrown = 0;
		for (int32 D = 0; D <= 6000; D += 10)
		{
			const int32 Tufts = CubeVisibleFaces(ELayer::Tufts, 1000, D, Scale);
			const int32 Crown = CubeVisibleFaces(ELayer::Crown, 1000, D, Scale);
			const int32 Tree = CubeVisibleFaces(ELayer::Birch, 1000, D, Scale);
			bCovered &= (Crown == 1000 || Tree == 1000) && Tufts >= PrevTufts && Crown >= PrevCrown;
			bCovered &= Tufts-PrevTufts <= 8 && Crown-PrevCrown <= 23;
			bCovered &= D > 2000 || (Tufts == 0 && Crown == 0);
			bCovered &= D < 4800 || (Tufts == 1000 && Tree == 0);
			PrevTufts = Tufts;
			PrevCrown = Crown;
		}
	}
	TestTrue(TEXT("continuous crown coverage and gradual tuft counts in both directions"), bCovered);

	FCubeMeadowLayers Layers;
	auto* Tree = NewObject<UCubeDetailComponent>();
	auto* Grass = NewObject<UInstancedStaticMeshComponent>();
	Layers.AddTree(Tree);
	Layers.AddGrass(Grass, 3550);
	for (bool bEnabled : {true, false, true})
	{
		Layers.SetHorizon(bEnabled);
		int32 StartCull, EndCull;
		Grass->GetCullDistances(StartCull, EndCull);
		TestTrue(TEXT("resident foliage follows horizon toggles"),
			Tree->DistanceLayer == (bEnabled ? ELayer::Birch : ELayer::Surface) &&
			StartCull == 0 && EndCull == (bEnabled ? 3550 : 0));
	}

	const FCubeTerrainGenerator Near(20261125, 10, false, true);
	const int32 Start = CubeWorldLayout::StartVoxel / 16;
	FCubeChunkMeshData Rock;
	if (!FCubeChunkMesher::Build(Near, Start-27, Start+26, Rock, nullptr, true,
		FCubeChunkMesher::EGrid::MeadowBase)) return false;
	int32 Walls = 0;
	bool bValid = true;
	for (const auto& Tile : Rock.GroundTiles)
	{
		bValid &= UCubeDetailComponent::Pack(Tile).IsValid();
		// Exclude the four skirts. All other vertical faces are rock risers.
		for (int32 I = 41*41; I < Tile.Positions.Num()-4*40*4; I += 4)
		{
			if (Tile.Normals[I].Z > .5) continue;
			++Walls;
			const FVector A = Tile.Positions[I], B = Tile.Positions[I+1];
			const FVector C = Tile.Positions[I+2], D = Tile.Positions[I+3];
			bValid &= FVector::Dist2D(A,D) == 0 && FVector::Dist2D(B,C) == 0;
			bValid &= ((B-A)^(C-A) | Tile.Normals[I]) >= 0;
		}
	}
	TestTrue(TEXT("valid vertical faces between adjacent rock treads"), bValid && Walls > 100);
	UE_LOG(LogTemp, Display, TEXT("CUBE_ROCK_TEST walls=%d"), Walls);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCubeLandscapeTest, "CubeGame.World.MeadowLandscape",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCubeLandscapeTest::RunTest(const FString& Parameters)
{
	constexpr int32 Seed = 20261125, Start = CubeWorldLayout::StartVoxel / 16;
	const FCubeTerrainGenerator Near(Seed, 10, false, true), Far(Seed, 2, false, true);
	const FCubeTerrainGenerator Fine(Seed, 50, false, true), Other(Seed+1, 10, false, true), Classic(Seed, 10);
	using EGrid = FCubeChunkMesher::EGrid;
	FCubeChunkMeshData A, B, Distant, Revisit;
	const int32 X = Start-24, Z = Start+27;
	if (!FCubeChunkMesher::Build(Near, X, Z, A, nullptr, true, EGrid::MeadowBase)
		|| !FCubeChunkMesher::Build(Near, X+1, Z, B, nullptr, true, EGrid::MeadowBase)
		|| !FCubeChunkMesher::Build(Far, X, Z, Distant, nullptr, true, EGrid::Horizon)
		|| !FCubeChunkMesher::Build(Near, X, Z, Revisit, nullptr, true, EGrid::MeadowBase)) return false;
	TestTrue(TEXT("returning after another build preserves terrain"), A.VoxelHash == Revisit.VoxelHash && A.Habitat == Revisit.Habitat);
	bool bSeam = true;
	for (int32 I = 0; I <= 160; ++I)
		bSeam &= A.Site(16, I*.1).Equals(B.Site(0, I*.1)) && A.Site(16, I*.1).Equals(Distant.Site(16, I*.1));
	TestTrue(TEXT("rock, woodland and moisture cross chunk and LOD borders"), bSeam);
	CubeMeadow::Prepare(A, Seed);
	CubeMeadow::FBatch Plants;
	TArray<FTransform> Trees;
	CubeMeadow::Scatter(Plants, Distant, Seed, 4, Trees, &Far);
	bool bSame = Trees.Num() == 2 && A.Plants->Trees.Num() == 2;
	for (int32 I = 0; bSame && I < Trees.Num(); ++I) bSame &= Trees[I].Equals(A.Plants->Trees[I]);
	TestTrue(TEXT("paired birches retain their exact poses"), bSame);
	int32 Rocks = 0, Glades = 0, Hollows = 0;
	bool bMatches = true;
	for (int32 K = -3; K <= 4; ++K)
	{
		const int32 CX = Start - 25 + (K == 4 ? 1 : K), CY = Start + (K == 4 ? 29 : 26);
		if (!FCubeChunkMesher::Build(Near, CX, CY, A, nullptr, true, EGrid::MeadowBase)) return false;
		CubeMeadow::Prepare(A, Seed);
		for (const auto& Group : A.Plants->Instances)
		for (const FTransform& Pose : Group)
		{
			const FVector P = Pose.GetTranslation();
			bMatches &= A.Site(P.X*.01, P.Y*.01).X <= .56f;
		}
		for (int32 I = 0; I < 16; ++I)
		for (int32 J = 0; J < 16; ++J)
		{
			const auto Site = A.Site(I,J);
			Rocks += Site.X > .8f;
			Glades += Site.Y < .1f && Site.X < .1f;
			Hollows += Site.Z > .4f;
			const int32 Fx = (CX*16+I)*50, Fz = (CY*16+J)*50;
			const auto& Tile = A.GroundTiles[(I/4)*4+J/4];
			const double H = Tile.Positions[(I%4)*10*41+(J%4)*10].Z;
			bMatches &= FMath::Abs(H - (Fine.FineSurfaceTop(Fx,Fz)+1)*2) <= 2;
		}
	}
	TestTrue(TEXT("no plants on exposed stone and ground queries agree within one step"), bMatches);
	TestTrue(TEXT("reference sites include rock, open meadow and lowland"), Rocks > 0 && Glades > 0 && Hollows > 0);
	const double Px = CubeWorldLayout::StartVoxel-375, Pz = CubeWorldLayout::StartVoxel+472;
	TestTrue(TEXT("new relief depends on seed and mode"), Near.TotalHeight(Px,Pz) != Other.TotalHeight(Px,Pz)
		&& Near.TotalHeight(Px,Pz) != Classic.TotalHeight(Px,Pz));
	UE_LOG(LogTemp, Display, TEXT("CUBE_LANDSCAPE rocks=%d glades=%d hollows=%d pair=%d"), Rocks, Glades, Hollows, Trees.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCubeHorizonTest, "CubeGame.World.Horizon",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCubeHorizonTest::RunTest(const FString& Parameters)
{
	constexpr int32 Seed = 20261125;
	constexpr int32 Start = CubeWorldLayout::StartVoxel / CubeWorldLayout::ChunkSize;
	const FCubeTerrainGenerator Local(Seed, CubeMeadow::BaseSubdiv), Far(Seed, FCubeHorizon::Subdiv);
	using EGrid = FCubeChunkMesher::EGrid;
	FCubeChunkMeshData A, B, Base;
	if (!FCubeChunkMesher::Build(Far, Start, Start, A, nullptr, true, EGrid::Horizon) ||
		!FCubeChunkMesher::Build(Far, Start+1, Start, B, nullptr, true, EGrid::Horizon) ||
		!FCubeChunkMesher::Build(Local, Start, Start, Base, nullptr, true, EGrid::MeadowBase)) return false;
	if (!TestTrue(TEXT("one section per distant cell"), A.GroundTiles.Num() == 1 && B.GroundTiles.Num() == 1)) return false;
	const int32 N = Far.GetChunkFineSize();
	bool bSeam = true;
	for (int32 I = 0; I <= N; ++I)
	{
		const FVector P = A.GroundTiles[0].Positions[N*(N+1)+I];
		bSeam &= P.Equals(B.GroundTiles[0].Positions[I] + FVector(1600,0,0)) && int32(P.Z) % 2 == 0;
	}
	TestTrue(TEXT("shared 2 cm elevation across distant borders"), bSeam);
	CubeMeadow::FBatch ClosePlants, FarPlants;
	TArray<FTransform> CloseTree, FarTree;
	CubeMeadow::Scatter(ClosePlants, Base, Seed, 0, CloseTree);
	CubeMeadow::Scatter(FarPlants, A, Seed, 4, FarTree, &Far);
	TestTrue(TEXT("the same birch root, orientation and scale across levels"),
		CloseTree.Num() == 1 && FarTree.Num() == 1 && CloseTree[0].Equals(FarTree[0]));
	int32 Tufts = 0, Blades = 0;
	for (int32 Id = 13; Id < CubeMeadow::FBatch::Count; ++Id)
	{
		Tufts += FarPlants.Instances[Id].Num();
		Blades += ClosePlants.Instances[Id].Num();
	}
	TestTrue(TEXT("sparse tufts replace dense blades"), Tufts > 0 && Tufts * 3 < Blades);
	FCubeMeshSectionData Source;
	for (int32 X : {0, 0, 20})
	for (int32 I = 0; I < 4; ++I)
	{
		Source.Positions.Add(FVector(X, I%2, I/2));
		Source.Colors.Add(FColor::Green);
	}
	const auto Crown = FCubeHorizon::SimplifyTree(Source);
	TestEqual(TEXT("coincident and internal faces removed"), Crown.NumQuads(), 10);
	TestTrue(TEXT("valid render buffers"), UCubeDetailComponent::Pack(Crown).IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCubeMeadowScatterTest, "CubeGame.World.MeadowScatter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCubeMeadowScatterTest::RunTest(const FString& Parameters)
{
	FCubeChunkMeshData Data;
	Data.ChunkX = CubeWorldLayout::StartVoxel / 16 - 25;
	Data.ChunkZ = CubeWorldLayout::StartVoxel / 16 + 26;
	Data.VoxelSubdiv = 4;
	Data.PixelSizeUU = 25;
	Data.SurfaceTops.Init(600, 64 * 64);
	auto Sample = [&Data](int32 Seed, int32 Ring)
	{
		CubeMeadow::FBatch Out;
		TArray<FTransform> Tree;
		CubeMeadow::Scatter(Out, Data, Seed, Ring, Tree);
		return Out;
	};
	const auto Near = Sample(20261125, 0);
	const auto Other = Sample(20261126, 0);
	const auto Revisit = Sample(20261125, 0);
	const auto Far = Sample(20261125, 2);
	int32 Total = 0, Distant = 0;
	bool bStable = true, bDifferent = false, bAnchored = true;
	for (int32 Id = 0; Id < CubeMeadow::FBatch::Count; ++Id)
	{
		const auto& P = Near.Instances[Id];
		const auto& F = Far.Instances[Id];
		Total += P.Num();
		Distant += F.Num();
		bDifferent |= Other.Instances[Id].Num() != P.Num();
		bStable &= P.Num() == Revisit.Instances[Id].Num() && F.Num() <= P.Num();
		for (int32 I = 0; I < P.Num() && bStable; ++I)
		{
			bStable &= P[I].Equals(Revisit.Instances[Id][I]) && (!F.IsValidIndex(I) || P[I].Equals(F[I]));
			const FVector V = P[I].GetLocation();
			bAnchored &= V.X >= 0 && V.X < 1600 && V.Y >= 0 && V.Y < 1600 && V.Z < 15000 && V.Z >= 14990;
		}
	}
	TestTrue(TEXT("identical plants and transforms in every ring"), bStable && bDifferent && Distant > 0 && Total == Distant);
	TestTrue(TEXT("plant roots stay inside their tile, under the surface"), bAnchored);
	Data.SurfaceTops.Init(2, 64 * 64);
	const auto Water = Sample(20261125, 1);
	for (const auto& Instances : Water.Instances) TestTrue(TEXT("no plants in water"), Instances.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCubeMeadowEdgeTest, "CubeGame.World.MeadowEdges",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCubeMeadowEdgeTest::RunTest(const FString& Parameters)
{
	const int32 Start = CubeWorldLayout::StartVoxel / 16;
	FCubeChunkMeshData Prev;
	for (int32 Ring = 0; Ring < 3; ++Ring)
	{
		const int32 Sub = Ring == 0 ? 50 : Ring == 1 ? 10 : 4;
		const int32 N = CubeWorldLayout::ChunkFineSize(Sub);
		const FCubeTerrainGenerator Terrain(20261125, Sub);
		FCubeChunkMeshData Mesh;
		if (!TestTrue(TEXT("build hillside tile"), FCubeChunkMesher::Build(Terrain, Start + 11 + Ring, Start, Mesh, nullptr, true)))
			return false;
		if (!TestEqual(TEXT("one root height per column"), Mesh.SurfaceTops.Num(), N*N)) return false;
		int32 Edges = 0;
		for (int32 V = 0; V < Mesh.Opaque.Positions.Num(); V += 4)
		{
			const FVector P = Mesh.Opaque.Positions[V];
			const FVector Normal = Mesh.Opaque.Normals[V];
			if ((Normal.X < 0 && P.X == 0) || (Normal.X > 0 && P.X == 1600) ||
				(Normal.Y < 0 && P.Y == 0) || (Normal.Y > 0 && P.Y == 1600))
			{
				const double Span = FMath::Abs(P.Z - Mesh.Opaque.Positions[V + 2].Z);
				if (Span >= 200) ++Edges;
			}
		}
		TestEqual(TEXT("four sealed sides"), Edges, 4*N);
		if (Ring > 0)
		{
			const int32 OldN = CubeWorldLayout::ChunkFineSize(Prev.VoxelSubdiv);
			bool bCovered = true;
			for (int32 Cm = 0; Cm < 1600; ++Cm)
			{
				const double Left = Prev.SurfaceTops[(OldN-1)*OldN + Cm*OldN/1600] * Prev.PixelSizeUU;
				const double Right = Mesh.SurfaceTops[Cm*N/1600] * Mesh.PixelSizeUU;
				bCovered &= FMath::Abs(Left - Right) < 200;
			}
			TestTrue(TEXT("adjacent levels overlap along full edge"), bCovered);
		}
		Prev = MoveTemp(Mesh);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCubeTileBufferTest, "CubeGame.World.TileBuffers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCubeTileBufferTest::RunTest(const FString& Parameters)
{
	FCubeMeshSectionData Mesh;
	TestFalse(TEXT("empty tile rejected"), UCubeDetailComponent::Pack(Mesh).IsValid());
	Mesh.Positions = {FVector(0,0,20), FVector(2,0,20), FVector(2,2,20), FVector(0,2,20)};
	Mesh.Normals.Init(FVector::UpVector, 4);
	Mesh.Colors.Init(FColor::Green, 4);
	Mesh.Triangles = {0,2,1,0,3,2};
	auto* Layer = NewObject<UCubeDetailComponent>();
	Layer->Buffers = UCubeDetailComponent::Pack(Mesh);
	if (!TestTrue(TEXT("packed complete quad"), Layer->Buffers.IsValid())) return false;
	TestEqual(TEXT("four shared corners"), Layer->VertexCount(), 4);
	TestEqual(TEXT("one quad"), Layer->FaceCount(), 1);
	const auto Bounds = Layer->CalcBounds(FTransform(FVector(400,-800,10)));
	TestTrue(TEXT("bounds track translated tile"), Bounds.Origin.Equals(FVector(401,-799,30)) &&
		Bounds.BoxExtent.Equals(FVector(1,1,0)));
	Mesh.Triangles[3] = 4;
	TestFalse(TEXT("out of range index rejected"), UCubeDetailComponent::Pack(Mesh).IsValid());
	Mesh.Triangles[3] = 0;
	Mesh.Colors.Pop();
	TestFalse(TEXT("missing colour rejected"), UCubeDetailComponent::Pack(Mesh).IsValid());
	auto* Second = NewObject<UCubeDetailComponent>();
	Second->Buffers = Layer->Buffers;
	Layer->Buffers.Reset();
	TestEqual(TEXT("retired layer has no vertices"), Layer->VertexCount(), 0);
	TestEqual(TEXT("another instance keeps the shared geometry"), Second->VertexCount(), 4);
	Second->Buffers.Reset();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCubeResidentGroundTest, "CubeGame.World.ResidentGround",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCubeResidentGroundTest::RunTest(const FString& Parameters)
{
	const FCubeTerrainGenerator Base(20261125, CubeMeadow::BaseSubdiv), Fine(20261125, 50);
	const int32 X = CubeWorldLayout::StartVoxel / 16 + 11, Z = CubeWorldLayout::StartVoxel / 16;
	FCubeChunkMeshData A, B, D;
	using EGrid = FCubeChunkMesher::EGrid;
	FCubeChunkMesher::Build(Base, X, Z, A, nullptr, true, EGrid::MeadowBase);
	FCubeChunkMesher::Build(Base, X+1, Z, B, nullptr, true, EGrid::MeadowBase);
	FCubeChunkMesher::Build(Fine, X*4, Z*4, D, nullptr, true, EGrid::DetailTile);
	if (!TestEqual(TEXT("sixteen replaceable patches"), A.GroundTiles.Num(), 16) || B.GroundTiles.Num() != 16) return false;
	TestEqual(TEXT("4m detail has true 2cm cells"), D.Columns, 40000);
	const FCubeTerrainGenerator Mid(20261125, 20);
	FCubeChunkMeshData Transition;
	FCubeChunkMesher::Build(Mid, X*4, Z*4, Transition, nullptr, true, EGrid::DetailTile);
	TestEqual(TEXT("5 cm horizontal sampling"), Transition.Columns, 6400);
	bool bValid = true;
	for (const FCubeChunkMeshData* Tile : {&D, &Transition})
	{
		const auto& Mesh = Tile->Opaque;
		bValid &= Mesh.Positions.Num() == Mesh.Colors.Num() && Mesh.Positions.Num() == Mesh.Normals.Num();
		for (int32 I : Mesh.Triangles) bValid &= Mesh.Positions.IsValidIndex(I);
		for (const FVector& P : Mesh.Positions) bValid &= FMath::Fmod(P.Z, 2.) == 0.;
	}
	TestTrue(TEXT("both mesh levels have valid shared indices and 2 cm risers"), bValid);
	const int32 W = 4 * CubeMeadow::BaseSubdiv;
	TestEqual(TEXT("resident grid and skirts counted"), A.NumQuads() - A.Water.NumQuads(), 16 * (W*W + 4*W));
	TestTrue(TEXT("resident buffers counted"), A.NumVertices() >= 16*(W+1)*(W+1) && A.NumBytes() > 0);
	bool bSeam = true, bHeight = true;
	for (int32 T = 0; T < 4; ++T)
	for (int32 I = 0; I <= W; ++I)
	{
		const FVector P = A.GroundTiles[12+T].Positions[W*(W+1)+I];
		const FVector Q = B.GroundTiles[T].Positions[I] + FVector(1600,0,0);
		bSeam &= P.Equals(Q);
		const int32 FineTop = Fine.FineSurfaceTop((X+1)*800, Z*800 + (T*W+I)*5);
		bHeight &= FMath::Abs(P.Z - 2.0*(FineTop+1)) <= 2.0 && int32(P.Z)%2 == 0;
	}
	TestTrue(TEXT("shared border vertices coincide"), bSeam);
	TestTrue(TEXT("2 cm height steps also in the distance"), bHeight);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCubeScaleSitesTest, "CubeGame.World.ScaleSites",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCubeScaleSitesTest::RunTest(const FString& Parameters)
{
	const FCubeTerrainGenerator Terrain(20261125, 50);
	const int32 Start = CubeWorldLayout::StartVoxel;
	for (const bool bHill : {false, true})
	{
		const int32 X = Start + (bHill ? 176 : -400);
		const int32 Z = Start + (bHill ? 0 : 416) + 8;
		const auto Site = Terrain.SampleTerrain(X + 6, Z);
		const float Rise = Terrain.TotalHeight(X + 14, Z) - Terrain.TotalHeight(X + 2, Z);
		TestTrue(TEXT("landform at scale markers"), Site.Landform == (bHill ? ECubeLandform::Hill : ECubeLandform::Plain));
		TestTrue(TEXT("12 m sightline remains representative"), bHill ? Rise > 2.f : FMath::Abs(Rise) < .75f);
		UE_LOG(LogTemp, Display, TEXT("CUBE_SCALE_SITE hill=%d rise_12m=%.3f"), bHill, Rise);
	}
	return true;
}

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCubeVoxelSubdivTest, "CubeGame.World.VoxelSubdiv",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCubeVoxelSubdivTest::RunTest(const FString& Parameters)
{
	const int32 Start = CubeWorldLayout::StartVoxel;
	const int32 ChunkX = CubeWorldLayout::FloorDiv(Start, CubeWorldLayout::ChunkSize) + 1;
	const int32 ChunkZ = CubeWorldLayout::FloorDiv(Start, CubeWorldLayout::ChunkSize) - 2;

	struct FCase
	{
		int32 Sub;
		float SizeUU;
	};
	const FCase Cases[] = { { 1, 100.0f }, { 2, 50.0f }, { 4, 25.0f }, { 8, 12.5f }, { 10, 10.0f }, { 12, 100.0f / 12.0f }, { 20, 5.0f }, { 25, 4.0f }, { 30, 100.0f / 30.0f }, { 40, 2.5f }, { 50, 2.f }, { 64, 1.5625f } };

	float ReferenceTopFaceMeters[16] = {};
	for (const FCase& Case : Cases)
	{
		const FCubeTerrainGenerator GeneratorA(20261125, Case.Sub);
		const FCubeTerrainGenerator GeneratorB(20261125, Case.Sub);
		const FCubeTerrainGenerator GeneratorOther(20261126, Case.Sub);

		TestTrue(FString::Printf(TEXT("sub %d voxel size uu"), Case.Sub), FMath::IsNearlyEqual(GeneratorA.GetPixelSizeUU(), Case.SizeUU, 0.01f));
		TestEqual(FString::Printf(TEXT("sub %d chunk fine size"), Case.Sub), GeneratorA.GetChunkFineSize(), 16 * Case.Sub);
		TestEqual(FString::Printf(TEXT("sub %d normalized round trip"), Case.Sub), GeneratorA.GetSubdiv(), Case.Sub);

		FCubeChunkMeshData First;
		FCubeChunkMeshData Second;
		FCubeChunkMeshData Other;
		TestTrue(FString::Printf(TEXT("sub %d chunk A built"), Case.Sub), FCubeChunkMesher::Build(GeneratorA, ChunkX, ChunkZ, First));
		TestTrue(FString::Printf(TEXT("sub %d chunk B built"), Case.Sub), FCubeChunkMesher::Build(GeneratorB, ChunkX, ChunkZ, Second));
		TestTrue(FString::Printf(TEXT("sub %d chunk other seed built"), Case.Sub), FCubeChunkMesher::Build(GeneratorOther, ChunkX, ChunkZ, Other));

		TestTrue(FString::Printf(TEXT("sub %d geometry"), Case.Sub), First.NumQuads() > 0);
		TestEqual(FString::Printf(TEXT("sub %d deterministic voxel hash"), Case.Sub), First.VoxelHash, Second.VoxelHash);
		TestEqual(FString::Printf(TEXT("sub %d deterministic vertices"), Case.Sub), First.NumVertices(), Second.NumVertices());
		TestTrue(FString::Printf(TEXT("sub %d seed sensitive"), Case.Sub), First.VoxelHash != Other.VoxelHash);
		TestEqual(FString::Printf(TEXT("sub %d mesh subdiv"), Case.Sub), First.VoxelSubdiv, Case.Sub);
		TestTrue(FString::Printf(TEXT("sub %d mesh pixel uu"), Case.Sub), FMath::IsNearlyEqual(First.PixelSizeUU, Case.SizeUU, 0.01f));
		TestEqual(FString::Printf(TEXT("sub %d render columns"), Case.Sub), First.Columns, 16 * Case.Sub * 16 * Case.Sub);
		TestEqual(FString::Printf(TEXT("sub %d native columns"), Case.Sub), First.NativeColumns, 256);
		TestTrue(FString::Printf(TEXT("sub %d bounded band"), Case.Sub), First.VoxelMaxY > First.VoxelMinY);
		TestEqual(FString::Printf(TEXT("sub %d floating voxels"), Case.Sub), First.FloatingVoxels, 0);
		TestEqual(FString::Printf(TEXT("sub %d open caves"), Case.Sub), First.OpenCaves, 0);
		TestTrue(FString::Printf(TEXT("sub %d generator cave carving off for first biome"), Case.Sub), !GeneratorA.IsCaveCarvingEnabled());

		// Same seed, same world shape: the continuous height field does not depend on the subdivision, so the top face
		// in metres differs between 100/50/25 uu voxels by less than one native voxel (quantisation only).
		float MaxDeltaMeters = 0.0f;
		for (int32 Index = 0; Index < 16; ++Index)
		{
			const int32 NativeX = Start + Index * 37 - 300;
			const int32 NativeZ = Start - Index * 23 + 140;
			const int32 TopFine = GeneratorA.FineSurfaceTop(NativeX * Case.Sub, NativeZ * Case.Sub);
			const float TopFaceMeters = static_cast<float>(TopFine + 1) / static_cast<float>(Case.Sub);
			if (Case.Sub == 1)
			{
				ReferenceTopFaceMeters[Index] = TopFaceMeters;
			}
			else
			{
				MaxDeltaMeters = FMath::Max(MaxDeltaMeters, FMath::Abs(TopFaceMeters - ReferenceTopFaceMeters[Index]));
			}
		}
		if (Case.Sub > 1)
		{
			TestTrue(FString::Printf(TEXT("sub %d same world shape as sub 1 (delta %.3f m)"), Case.Sub, MaxDeltaMeters), MaxDeltaMeters < 1.0001f);
		}

		UE_LOG(LogTemp, Display, TEXT("CUBE_TEST_SUBDIV seed=20261125 sub=%d voxel_uu=%.2f chunk=(%d,%d) quads=%d verts=%d water_quads=%d caves=%d floating=%d surface=[%d..%d] band=[%d..%d] build_ms=%.2f hash=%016llX shape_delta_m=%.3f"),
			Case.Sub, GeneratorA.GetPixelSizeUU(), ChunkX, ChunkZ, First.NumQuads(), First.NumVertices(), First.Water.NumQuads(), First.OpenCaves, First.FloatingVoxels,
			First.MinSurface, First.MaxSurface, First.VoxelMinY, First.VoxelMaxY, First.BuildMilliseconds,
			static_cast<uint64>(First.VoxelHash), MaxDeltaMeters);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCubeFineSurfaceTest, "CubeGame.World.FineSurface",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCubeFineSurfaceTest::RunTest(const FString& Parameters)
{
	const int32 Start = CubeWorldLayout::StartVoxel;
	FCubeColumn Turf;
	Turf.SurfaceWord = CubeVoxel::Pack(105, 180, 35, int32(CubeVoxel::EMaterial::Grass));
	Turf.BandWord = Turf.RockWord = CubeVoxel::Pack(120, 110, 100, int32(CubeVoxel::EMaterial::Stone));
	for (int32 Sub : {25, 30, 40, 50, 64})
	{
		const FCubeTerrainGenerator Terrain(20261125, Sub);
		TSet<uint32> Shades;
		for (int32 I = 0; I < 32; ++I)
		{
			uint32 Top, Band, RepeatTop, RepeatBand;
			Terrain.ComputeFineWords(Turf, Start * Sub + I, Start * Sub, 0.f, Top, Band);
			Terrain.ComputeFineWords(Turf, Start * Sub + I, Start * Sub, 0.f, RepeatTop, RepeatBand);
			TestEqual(TEXT("reproducible fine colour"), Top, RepeatTop);
			TestEqual(TEXT("reproducible soil colour"), Band, RepeatBand);
			TestEqual(TEXT("flat turf retains grass id"), CubeVoxel::Material(Top), int32(CubeVoxel::EMaterial::Grass));
			Shades.Add(Top);
		}
		TestTrue(TEXT("near spawn adjacent voxels retain distinct colour samples"), Shades.Num() >= 12);
		UE_LOG(LogTemp, Display, TEXT("CUBE_FINE_SURFACE sub=%d shades_32=%d"), Sub, Shades.Num());
	}

	const FCubeTerrainGenerator Terrain(20261125, 25);
	FCubeChunkMeshData Chunk;
	const int32 Origin = Start / CubeWorldLayout::ChunkSize;
	if (!TestTrue(TEXT("spawn chunk built"), FCubeChunkMesher::Build(Terrain, Origin, Origin, Chunk)))
	{
		return false;
	}
	const FCubeMeshSectionData& Mesh = Chunk.Opaque;
	int32 Reversed = 0;
	int32 Recessed = 0;
	int32 TopFaces = 0;
	for (int32 T = 0; T < Mesh.Triangles.Num(); T += 3)
	{
		const int32 A = Mesh.Triangles[T];
		const FVector AB = Mesh.Positions[Mesh.Triangles[T + 1]] - Mesh.Positions[A];
		const FVector AC = Mesh.Positions[Mesh.Triangles[T + 2]] - Mesh.Positions[A];
		Reversed += FVector::DotProduct(FVector::CrossProduct(AB, AC), Mesh.Normals[A]) >= 0.0;
	}
	for (int32 V = 0; V < Mesh.Positions.Num(); V += 4)
	{
		if (Mesh.Normals[V].Z != 1.0) continue;
		++TopFaces;
		Recessed += Mesh.Colors[V] != Mesh.Colors[V + 1] || Mesh.Colors[V] != Mesh.Colors[V + 2]
			|| Mesh.Colors[V] != Mesh.Colors[V + 3];
	}
	TestEqual(TEXT("clockwise triangles relative to all face normals"), Reversed, 0);
	TestEqual(TEXT("one physical top per fine column"), TopFaces, Chunk.Columns);
	TestTrue(TEXT("contact shading present on recessed corners"), Recessed > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCubeChunkSeamsTest, "CubeGame.World.ChunkSeams",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCubeChunkSeamsTest::RunTest(const FString& Parameters)
{
	const int32 Start = CubeWorldLayout::StartVoxel;
	const int32 ChunkX = CubeWorldLayout::FloorDiv(Start, CubeWorldLayout::ChunkSize) - 1;
	const int32 ChunkZ = CubeWorldLayout::FloorDiv(Start, CubeWorldLayout::ChunkSize) + 2;

	// Watertight seam check: every triangle edge lying on the shared plane must be shared by exactly two triangles
	// (the two sides of the seam and the faces of both neighbouring columns). An edge with an odd count is a crack
	// unless it is a genuine open boundary of the two-chunk slab (band cut at the bottom/top or the slab's outer ends).
	auto CheckSeam = [](const FCubeChunkMeshData& DataA, const FCubeChunkMeshData& DataB, bool bXPlane, int32 PlaneFine,
		int32 OuterMin, int32 OuterMax, int32& OutEdges, int32& OutOdd, int32& OutHoles)
	{
		const int32 FineN = 16 * DataA.VoxelSubdiv;
		TMap<uint64, int32> EdgeCounts;
		auto Collect = [&](const FCubeChunkMeshData& Data)
		{
			const double Pixel = static_cast<double>(Data.PixelSizeUU);
			const int32 OriginX = Data.ChunkX * FineN;
			const int32 OriginZ = Data.ChunkZ * FineN;
			auto Visit = [&](const FCubeMeshSectionData& Section)
			{
				for (int32 T = 0; T + 2 < Section.Triangles.Num(); T += 3)
				{
					int32 Vx[3], Vy[3], Vz[3];
					for (int32 K = 0; K < 3; ++K)
					{
						const FVector& P = Section.Positions[Section.Triangles[T + K]];
						Vx[K] = OriginX + FMath::RoundToInt(P.X / Pixel);
						Vz[K] = OriginZ + FMath::RoundToInt(P.Y / Pixel);
						Vy[K] = FMath::RoundToInt(P.Z / Pixel);
					}
					for (int32 E = 0; E < 3; ++E)
					{
						const int32 I0 = E;
						const int32 I1 = (E + 1) % 3;
						const bool bOn0 = bXPlane ? Vx[I0] == PlaneFine : Vz[I0] == PlaneFine;
						const bool bOn1 = bXPlane ? Vx[I1] == PlaneFine : Vz[I1] == PlaneFine;
						if (!bOn0 || !bOn1)
						{
							continue;
						}
						int32 B0 = bXPlane ? Vz[I0] : Vx[I0];
						int32 B1 = bXPlane ? Vz[I1] : Vx[I1];
						const int32 A0 = Vy[I0];
						const int32 A1 = Vy[I1];
						if (A0 == A1 && B0 == B1)
						{
							continue;
						}
						if (A0 != A1 && B0 != B1)
						{
							continue; // quad diagonal, always shared by the two triangles of its quad
						}
						const int32 MinA = FMath::Min(A0, A1);
						const int32 MinB = FMath::Min(B0, B1);
						const uint64 Orient = (A0 != A1) ? 0ull : 1ull;
						const uint64 Key = (static_cast<uint64>(static_cast<uint32>(MinA)) << 32)
							| (static_cast<uint64>(static_cast<uint32>(MinB)) << 2) | Orient;
						EdgeCounts.FindOrAdd(Key) += 1;
					}
				}
			};
			Visit(Data.Opaque);
			Visit(Data.Water);
		};
		Collect(DataA);
		Collect(DataB);

		const int32 BandMin = FMath::Min(DataA.VoxelMinY, DataB.VoxelMinY);
		const int32 BandMax = FMath::Max(DataA.VoxelMaxY, DataB.VoxelMaxY);
		OutEdges = EdgeCounts.Num();
		OutOdd = 0;
		OutHoles = 0;
		for (const TPair<uint64, int32>& Pair : EdgeCounts)
		{
			if (Pair.Value % 2 == 0)
			{
				continue;
			}
			++OutOdd;
			const int32 MinA = static_cast<int32>(static_cast<uint32>(Pair.Key >> 32));
			const int32 MinB = static_cast<uint32>((Pair.Key >> 2) & 0x3FFFFFFFull);
			const bool bBoundary = MinA <= BandMin || MinA >= BandMax - 1 || MinB == OuterMin || MinB == OuterMax;
			if (!bBoundary)
			{
				++OutHoles;
			}
		}
		return OutEdges;
	};

	const int32 Subs[] = { 1, 2, 4, 8, 10, 12, 20, 25, 30, 40, 50, 64 };
	for (const int32 Sub : Subs)
	{
		const FCubeTerrainGenerator Generator(20261125, Sub);
		const int32 FineN = 16 * Sub;

		FCubeChunkMeshData Center;
		FCubeChunkMeshData Right;
		FCubeChunkMeshData Forward;
		TestTrue(FString::Printf(TEXT("sub %d center"), Sub), FCubeChunkMesher::Build(Generator, ChunkX, ChunkZ, Center));
		TestTrue(FString::Printf(TEXT("sub %d right"), Sub), FCubeChunkMesher::Build(Generator, ChunkX + 1, ChunkZ, Right));
		TestTrue(FString::Printf(TEXT("sub %d forward"), Sub), FCubeChunkMesher::Build(Generator, ChunkX, ChunkZ + 1, Forward));

		int32 EdgesX = 0, OddX = 0, HolesX = 0;
		int32 EdgesZ = 0, OddZ = 0, HolesZ = 0;
		CheckSeam(Center, Right, true, (ChunkX + 1) * FineN, ChunkZ * FineN, (ChunkZ + 1) * FineN, EdgesX, OddX, HolesX);
		CheckSeam(Center, Forward, false, (ChunkZ + 1) * FineN, ChunkX * FineN, (ChunkX + 1) * FineN, EdgesZ, OddZ, HolesZ);

		TestTrue(FString::Printf(TEXT("sub %d +X seam has triangles"), Sub), EdgesX > 0);
		TestTrue(FString::Printf(TEXT("sub %d +Z seam has triangles"), Sub), EdgesZ > 0);
		TestEqual(FString::Printf(TEXT("sub %d +X seam cracks (odd %d of %d)"), Sub, OddX, EdgesX), HolesX, 0);
		TestEqual(FString::Printf(TEXT("sub %d +Z seam cracks (odd %d of %d)"), Sub, OddZ, EdgesZ), HolesZ, 0);

		UE_LOG(LogTemp, Display, TEXT("CUBE_TEST_SEAM sub=%d voxel_uu=%.2f plane_edges_x=%d odd_x=%d cracks_x=%d plane_edges_z=%d odd_z=%d cracks_z=%d"),
			Sub, Generator.GetPixelSizeUU(), EdgesX, OddX, HolesX, EdgesZ, OddZ, HolesZ);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCubeNoFloatingVoxelsTest, "CubeGame.World.NoFloatingVoxels",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCubeNoFloatingVoxelsTest::RunTest(const FString& Parameters)
{
	// Same seed, same points as the visual review: every column in the first biome is a continuous solid pillar, so no
	// solid voxel can hang above air and no open cave band/roof is emitted.
	const int32 OriginChunkX = CubeWorldLayout::FloorDiv(CubeWorldLayout::StartVoxel, CubeWorldLayout::ChunkSize);
	const int32 OriginChunkZ = OriginChunkX;
	const FIntPoint Offsets[] =
	{
		{ 0, 0 }, { 1, 0 }, { -1, 2 }, { 3, -3 }, { -5, 4 }, { 11, 7 }
	};
	const int32 Subs[] = { 2, 4, 8, 10, 20, 25, 30, 40, 50, 64 };
	for (const int32 Sub : Subs)
	{
		const FCubeTerrainGenerator Generator(20261125, Sub);
		int32 TotalFloating = 0;
		int32 TotalCaves = 0;
		int32 TotalQuads = 0;
		for (const FIntPoint& Offset : Offsets)
		{
			FCubeChunkMeshData Data;
			TestTrue(FString::Printf(TEXT("sub %d chunk (%d,%d) built"), Sub, OriginChunkX + Offset.X, OriginChunkZ + Offset.Y),
				FCubeChunkMesher::Build(Generator, OriginChunkX + Offset.X, OriginChunkZ + Offset.Y, Data));
			TestEqual(FString::Printf(TEXT("sub %d chunk (%d,%d) floating voxels"), Sub, OriginChunkX + Offset.X, OriginChunkZ + Offset.Y), Data.FloatingVoxels, 0);
			TestEqual(FString::Printf(TEXT("sub %d chunk (%d,%d) open caves"), Sub, OriginChunkX + Offset.X, OriginChunkZ + Offset.Y), Data.OpenCaves, 0);
			TotalFloating += Data.FloatingVoxels;
			TotalCaves += Data.OpenCaves;
			TotalQuads += Data.NumQuads();
		}
		TestTrue(FString::Printf(TEXT("sub %d produced geometry"), Sub), TotalQuads > 0);
		UE_LOG(LogTemp, Display, TEXT("CUBE_TEST_NO_FLOATING seed=20261125 sub=%d voxel_uu=%.2f chunks=%d quads=%d floating=%d open_caves=%d"),
			Sub, Generator.GetPixelSizeUU(), static_cast<int32>(UE_ARRAY_COUNT(Offsets)), TotalQuads, TotalFloating, TotalCaves);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCubeReliefMetricsTest, "CubeGame.World.ReliefMetrics",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCubeReliefMetricsTest::RunTest(const FString& Parameters)
{
	const int32 Start = CubeWorldLayout::StartVoxel;

	// 1) Landform coverage over a 300 m window at 1 m spacing (ravines/gullies are narrow, so they need fine sampling).
	int32 TotalSamples = 0;
	int32 PlainCount = 0;
	int32 HillCount = 0;
	int32 UplandCount = 0;
	int32 LowlandCount = 0;
	int32 ValleyCount = 0;
	int32 RavineCount = 0;
	const int32 SampleSeeds[] = { 20261125, 20261126, 777 };
	for (const int32 SampleSeed : SampleSeeds)
	{
		const FCubeTerrainGenerator Generator(SampleSeed, 2);
		for (int32 Sz = -150; Sz <= 150; Sz += 1)
		{
			for (int32 Sx = -150; Sx <= 150; Sx += 1)
			{
				const FCubeReliefWeights W = Generator.ComputeReliefWeights(static_cast<double>(Start + Sx), static_cast<double>(Start + Sz), 0.0f);
				++TotalSamples;
				if (W.Ravine > 0.40f) { ++RavineCount; }
				else if (W.Valley > 0.55f) { ++ValleyCount; }
				else if (W.Lowland > 0.50f) { ++LowlandCount; }
				else if (W.Upland > 0.50f) { ++UplandCount; }
				else if (W.Plain > 0.50f) { ++PlainCount; }
				else { ++HillCount; }
			}
		}
	}

	// 2) Mountain presence on a coarse 6 km window (mountains are regional) for several seeds.
	int32 CoarseTotal = 0;
	int32 CoarseMountain = 0;
	float WorstMountainShare = 0.0f;
	for (const int32 SampleSeed : SampleSeeds)
	{
		const FCubeTerrainGenerator Generator(SampleSeed, 2);
		int32 SeedTotal = 0;
		int32 SeedMountain = 0;
		for (int32 Sz = -3000; Sz <= 3000; Sz += 100)
		{
			for (int32 Sx = -3000; Sx <= 3000; Sx += 100)
			{
				++SeedTotal;
				if (Generator.Mountain(Start + Sx, Start + Sz) > 0.15f)
				{
					++SeedMountain;
				}
			}
		}
		const float SeedShare = static_cast<float>(SeedMountain) / SeedTotal;
		UE_LOG(LogTemp, Display, TEXT("CUBE_TEST_RELIEF_MOUNTAIN seed=%d coarse=%d mountain=%d share=%.4f"), SampleSeed, SeedTotal, SeedMountain, SeedShare);
		TestTrue(FString::Printf(TEXT("seed %d: rare mountains remain"), SampleSeed), SeedShare > 0.002f);
		TestTrue(FString::Printf(TEXT("seed %d: mountains are rare"), SampleSeed), SeedShare < 0.03f);
		WorstMountainShare = FMath::Max(WorstMountainShare, SeedShare);
		if (SampleSeed == 20261125)
		{
			CoarseTotal = SeedTotal;
			CoarseMountain = SeedMountain;
		}
	}

	// 2b) Regional diversity over 5 km x 5 km at 50 m spacing for several seeds: every seed must contain plains,
	// hills, lowlands, uplands and valleys, and the alternating-province count along a 4 km line must stay moderate
	// (large continuous provinces, not a chaotic patchwork and not one uniform landform).
	{
		auto ProvinceOf = [](const FCubeReliefWeights& W) -> int32
		{
			if (W.Plain > 0.5f) { return 0; }
			if (W.Hills > 0.5f) { return 1; }
			if (W.Upland > 0.5f) { return 2; }
			if (W.Lowland > 0.5f) { return 3; }
			return 4;
		};
		for (const int32 SampleSeed : SampleSeeds)
		{
			const FCubeTerrainGenerator Generator(SampleSeed, 2);
			int32 ProvinceCounts[4] = {};
			int32 RegionTotal = 0;
			int32 LineChanges = 0;
			int32 LinePrevious = -1;
			for (int32 Sz = -2500; Sz <= 2500; Sz += 50)
			{
				for (int32 Sx = -2500; Sx <= 2500; Sx += 50)
				{
					const FCubeReliefWeights W = Generator.ComputeReliefWeights(static_cast<double>(Start + Sx), static_cast<double>(Start + Sz), 0.0f);
					const int32 Province = FMath::Min(ProvinceOf(W), 4);
					if (Province < 4)
					{
						++ProvinceCounts[Province];
					}
					++RegionTotal;
					if (Sz == 0 && Province < 4)
					{
						if (LinePrevious >= 0 && LinePrevious < 4 && Province != LinePrevious)
						{
							++LineChanges;
						}
						LinePrevious = Province;
					}
				}
			}
			// Valleys and ravines are narrow, so presence is measured along four 2 km lines at 2 m spacing.
			int32 ValleyHits = 0;
			int32 RavineHits = 0;
			for (int32 Line = 0; Line < 4; ++Line)
			{
				const int32 LineOffset = (Line - 1) * 700;
				for (int32 T = -1000; T <= 1000; T += 2)
				{
					const double Px = static_cast<double>(Start + (Line < 2 ? T : LineOffset));
					const double Pz = static_cast<double>(Start + (Line < 2 ? LineOffset : T));
					const FCubeReliefWeights W = Generator.ComputeReliefWeights(Px, Pz, 0.0f);
					if (W.Valley > 0.55f) { ++ValleyHits; }
					else if (W.Ravine > 0.40f) { ++RavineHits; }
				}
			}
			UE_LOG(LogTemp, Display, TEXT("CUBE_TEST_RELIEF_REGION seed=%d samples=%d plain=%d hill=%d upland=%d lowland=%d valley_hits=%d ravine_hits=%d line_changes_4km=%d"),
				SampleSeed, RegionTotal, ProvinceCounts[0], ProvinceCounts[1], ProvinceCounts[2], ProvinceCounts[3], ValleyHits, RavineHits, LineChanges);
			TestTrue(FString::Printf(TEXT("seed %d: regional plains"), SampleSeed), ProvinceCounts[0] * 100 > RegionTotal);
			TestTrue(FString::Printf(TEXT("seed %d: regional hills"), SampleSeed), ProvinceCounts[1] * 100 > RegionTotal);
			TestTrue(FString::Printf(TEXT("seed %d: regional uplands"), SampleSeed), ProvinceCounts[2] * 100 > RegionTotal);
			TestTrue(FString::Printf(TEXT("seed %d: regional lowlands"), SampleSeed), ProvinceCounts[3] * 100 > RegionTotal);
			TestTrue(FString::Printf(TEXT("seed %d: valleys cross the world (hits %d)"), SampleSeed, ValleyHits), ValleyHits > 20);
			TestTrue(FString::Printf(TEXT("seed %d: ravines exist (hits %d)"), SampleSeed, RavineHits), RavineHits > 5);
			TestTrue(FString::Printf(TEXT("seed %d: large provinces along a 4 km line (changes %d)"), SampleSeed, LineChanges), LineChanges >= 2 && LineChanges <= 24);
		}
	}

	// 3) SampleTerrain over 192 m at 4 m spacing: landform classes, slope classes and height range.
	int32 LandformCounts[9] = {};
	int32 SmoothSlopes = 0;
	int32 SteepSlopes = 0;
	float MinHeight = MAX_flt;
	float MaxHeight = -MAX_flt;
	int32 SampleTotal = 0;
	{
		const FCubeTerrainGenerator Generator(20261125, 2);
		for (int32 Sz = -96; Sz <= 96; Sz += 4)
		{
			for (int32 Sx = -96; Sx <= 96; Sx += 4)
			{
				const FCubeTerrainSample Sample = Generator.SampleTerrain(static_cast<double>(Start + Sx), static_cast<double>(Start + Sz));
				++SampleTotal;
				++LandformCounts[static_cast<int32>(Sample.Landform)];
				if (Sample.Slope < 0.30f) { ++SmoothSlopes; }
				if (Sample.Slope > 0.65f) { ++SteepSlopes; }
				MinHeight = FMath::Min(MinHeight, Sample.Height);
				MaxHeight = FMath::Max(MaxHeight, Sample.Height);
			}
		}
	}

	// 4) Height step per 0.5 m (one 50 uu voxel horizontally) over 48 m: no oversized cliffs in the start area.
	float MaxStepHalfMeter = 0.0f;
	{
		const FCubeTerrainGenerator Generator(20261125, 2);
		for (int32 Sz = -24; Sz <= 24; ++Sz)
		{
			for (int32 Sx = -24; Sx <= 24; ++Sx)
			{
				const double Px = static_cast<double>(Start + Sx);
				const double Pz = static_cast<double>(Start + Sz);
				const float H = Generator.TotalHeight(Px, Pz);
				MaxStepHalfMeter = FMath::Max(MaxStepHalfMeter, FMath::Abs(Generator.TotalHeight(Px + 0.5, Pz) - H));
				MaxStepHalfMeter = FMath::Max(MaxStepHalfMeter, FMath::Abs(Generator.TotalHeight(Px, Pz + 0.5) - H));
			}
		}
	}

	const float PlainShare = static_cast<float>(PlainCount) / TotalSamples;
	const float HillShare = static_cast<float>(HillCount) / TotalSamples;
	const float UplandShare = static_cast<float>(UplandCount) / TotalSamples;
	const float LowlandShare = static_cast<float>(LowlandCount) / TotalSamples;
	const float ValleyShare = static_cast<float>(ValleyCount) / TotalSamples;
	const float RavineShare = static_cast<float>(RavineCount) / TotalSamples;
	const float MountainShare = static_cast<float>(CoarseMountain) / CoarseTotal;

	UE_LOG(LogTemp, Display, TEXT("CUBE_TEST_RELIEF_WEIGHTS seeds=%d samples=%d plain=%.3f hill=%.3f upland=%.3f lowland=%.3f valley=%.3f ravine=%.3f mountain_6km=%.4f mountain_worst=%.4f"),
		static_cast<int32>(UE_ARRAY_COUNT(SampleSeeds)), TotalSamples, PlainShare, HillShare, UplandShare, LowlandShare, ValleyShare, RavineShare, MountainShare, WorstMountainShare);
	UE_LOG(LogTemp, Display, TEXT("CUBE_TEST_RELIEF_SAMPLE total=%d water=%d shore=%d plain=%d lowland=%d hill=%d upland=%d valley=%d ravine=%d mountain=%d smooth=%.3f steep=%.3f height=[%.1f..%.1f] max_step_0.5m=%.2f"),
		SampleTotal,
		LandformCounts[static_cast<int32>(ECubeLandform::Water)], LandformCounts[static_cast<int32>(ECubeLandform::Shore)],
		LandformCounts[static_cast<int32>(ECubeLandform::Plain)], LandformCounts[static_cast<int32>(ECubeLandform::Lowland)],
		LandformCounts[static_cast<int32>(ECubeLandform::Hill)], LandformCounts[static_cast<int32>(ECubeLandform::Upland)],
		LandformCounts[static_cast<int32>(ECubeLandform::Valley)], LandformCounts[static_cast<int32>(ECubeLandform::Ravine)],
		LandformCounts[static_cast<int32>(ECubeLandform::Mountain)],
		static_cast<float>(SmoothSlopes) / SampleTotal, static_cast<float>(SteepSlopes) / SampleTotal, MinHeight, MaxHeight,
		MaxStepHalfMeter);

	TestTrue(TEXT("plains generated"), PlainShare > 0.01f);
	TestTrue(TEXT("hills generated"), HillShare > 0.01f);
	TestTrue(TEXT("uplands generated"), UplandShare > 0.01f);
	TestTrue(TEXT("lowlands generated"), LowlandShare > 0.01f);
	TestTrue(TEXT("valleys generated"), ValleyShare > 0.01f);
	TestTrue(TEXT("ravines generated"), RavineShare > 0.002f);
	TestTrue(TEXT("smooth slopes present in sample"), SmoothSlopes > 0);
	TestTrue(TEXT("steep slopes present in sample"), SteepSlopes > 0);
	TestTrue(TEXT("terrain has natural height variation"), MaxHeight - MinHeight > 4.0f);
	TestTrue(TEXT("no oversized half-metre steps"), MaxStepHalfMeter < 2.6f);
	return true;
}

#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCubeReviewMaterialSetupTest, "CubeGame.Review.MaterialSetup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCubeReviewMaterialSetupTest::RunTest(const FString& Parameters)
{
	// Review-only display material: plain lit grey flagged for skeletal meshes, so the untouched voxel mannequins stay
	// readable next to the terrain while the project Substrate setting is off. Source character assets are not modified.
	const FString PackageName = TEXT("/Game/CubeGame/Materials/M_CubeReviewDisplay");
	const FString ObjectPath = PackageName + TEXT(".M_CubeReviewDisplay");
	if (UMaterial* Existing = LoadObject<UMaterial>(nullptr, *ObjectPath))
	{
		AddInfo(FString::Printf(TEXT("CUBE_REVIEW_MATERIAL exists=1 skeletal_flag=%d"), Existing->GetUsageByFlag(MATUSAGE_SkeletalMesh) ? 1 : 0));
		return Existing->GetUsageByFlag(MATUSAGE_SkeletalMesh);
	}

	UPackage* Package = CreatePackage(*PackageName);
	UMaterial* Mat = NewObject<UMaterial>(Package, TEXT("M_CubeReviewDisplay"), RF_Public | RF_Standalone);
	Mat->MaterialDomain = MD_Surface;
	Mat->BlendMode = BLEND_Opaque;
	Mat->SetShadingModel(MSM_DefaultLit);
	Mat->SetUsageByFlag(MATUSAGE_SkeletalMesh, true);

	UMaterialEditorOnlyData* EditorOnly = Mat->GetEditorOnlyData();
	UMaterialExpressionVectorParameter* Color = NewObject<UMaterialExpressionVectorParameter>(Mat, TEXT("BaseColorParam"));
	Color->Material = Mat;
	Color->ParameterName = TEXT("Color");
	Color->DefaultValue = FLinearColor(0.62f, 0.64f, 0.68f, 1.0f);
	EditorOnly->ExpressionCollection.AddExpression(Color);
	EditorOnly->BaseColor.Connect(0, Color);

	UMaterialExpressionConstant* Roughness = NewObject<UMaterialExpressionConstant>(Mat, TEXT("RoughnessConst"));
	Roughness->Material = Mat;
	Roughness->R = 0.85f;
	EditorOnly->ExpressionCollection.AddExpression(Roughness);
	EditorOnly->Roughness.Connect(0, Roughness);

	Mat->PostEditChange();
	Package->MarkPackageDirty();

	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	Args.SaveFlags = SAVE_NoError;
	Args.bSlowTask = false;
	const FString File = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
	const bool bSaved = UPackage::SavePackage(Package, Mat, *File, Args);
	AddInfo(FString::Printf(TEXT("CUBE_REVIEW_MATERIAL saved=%d skeletal_flag=%d file=%s"), bSaved ? 1 : 0, Mat->GetUsageByFlag(MATUSAGE_SkeletalMesh) ? 1 : 0, *File));
	return bSaved;
}
#endif

#endif // WITH_DEV_AUTOMATION_TESTS
