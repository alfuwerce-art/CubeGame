#include "CubeChunkMesher.h"

#include "CubeColumn.h"
#include "CubeTerrainGenerator.h"
#include "CubeVoxel.h"
#include "CubeWorldLayout.h"

namespace
{
	constexpr int32 FaceCount = 6;

	/** Face order: +X, -X, +Z, -Z, +Y(up), -Y(down) in voxel space (UE axes: X = voxel X, Y = voxel Z, Z = voxel Y). */
	struct FFaceDef
	{
		int32 Dx;
		int32 Dy;
		int32 Dz;
	};

	const FFaceDef FaceDirs[FaceCount] =
	{
		{ 1, 0, 0 },
		{ -1, 0, 0 },
		{ 0, 0, 1 },
		{ 0, 0, -1 },
		{ 0, 1, 0 },
		{ 0, -1, 0 },
	};

	/** Corner offsets (voxel space x, y, z) per face, counter-clockwise when seen from outside. */
	const int32 FaceCorners[FaceCount][4][3] =
	{
		// +X
		{ { 1, 0, 0 }, { 1, 0, 1 }, { 1, 1, 1 }, { 1, 1, 0 } },
		// -X
		{ { 0, 0, 1 }, { 0, 0, 0 }, { 0, 1, 0 }, { 0, 1, 1 } },
		// +Z (voxel z = UE Y)
		{ { 0, 0, 1 }, { 1, 0, 1 }, { 1, 1, 1 }, { 0, 1, 1 } },
		// -Z
		{ { 1, 0, 0 }, { 0, 0, 0 }, { 0, 1, 0 }, { 1, 1, 0 } },
		// +Y (up)
		{ { 0, 1, 0 }, { 1, 1, 0 }, { 1, 1, 1 }, { 0, 1, 1 } },
		// -Y (down)
		{ { 0, 0, 1 }, { 1, 0, 1 }, { 1, 0, 0 }, { 0, 0, 0 } },
	};

	const FColor WaterColor(62, 116, 180, 255);

	FORCEINLINE FVector VoxelToLocal(int32 Vx, int32 Vy, int32 Vz, int32 ChunkX0, int32 ChunkZ0)
	{
		return FVector(
			static_cast<double>(Vx - ChunkX0) * CubeWorldLayout::VoxelSizeUU,
			static_cast<double>(Vz - ChunkZ0) * CubeWorldLayout::VoxelSizeUU,
			static_cast<double>(Vy) * CubeWorldLayout::VoxelSizeUU);
	}

	void AppendQuad(FCubeMeshSectionData& Section, const FVector (&Corners)[4], const FVector& Normal, const FColor& Color)
	{
		const int32 Base = Section.Positions.Num();
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Section.Positions.Add(Corners[Index]);
			Section.Normals.Add(Normal);
			Section.Colors.Add(Color);
		}

		// Winding: Unreal treats clockwise triangles (seen from the front) as front faces; the corner order above is
		// counter-clockwise when seen from outside, so the indices are emitted in reverse order.
		Section.Triangles.Add(Base + 0);
		Section.Triangles.Add(Base + 2);
		Section.Triangles.Add(Base + 1);
		Section.Triangles.Add(Base + 0);
		Section.Triangles.Add(Base + 3);
		Section.Triangles.Add(Base + 2);
	}
}

FIntPoint FCubeChunkMesher::ChunkOrigin(int32 ChunkX, int32 ChunkZ)
{
	return FIntPoint(ChunkX * CubeWorldLayout::ChunkSize, ChunkZ * CubeWorldLayout::ChunkSize);
}

bool FCubeChunkMesher::Build(const FCubeTerrainGenerator& Terrain, int32 ChunkX, int32 ChunkZ, FCubeChunkMeshData& Out)
{
	const int32 N = CubeWorldLayout::ChunkSize;
	const int32 X0 = ChunkX * N;
	const int32 Z0 = ChunkZ * N;
	if (!CubeWorldLayout::IsInsideWorld(X0, Z0) || !CubeWorldLayout::IsInsideWorld(X0 + N - 1, Z0 + N - 1))
	{
		return false;
	}

	const double StartTime = FPlatformTime::Seconds();
	Out.ChunkX = ChunkX;
	Out.ChunkZ = ChunkZ;
	Out.Opaque.Reset();
	Out.Water.Reset();

	// --- base height grid with one extra ring (the steep test looks at +X and +Z neighbours).
	const int32 BaseDim = N + 3;
	TArray<float> BaseGrid;
	BaseGrid.SetNumUninitialized(BaseDim * BaseDim);
	for (int32 Ix = 0; Ix < BaseDim; ++Ix)
	{
		for (int32 Iz = 0; Iz < BaseDim; ++Iz)
		{
			BaseGrid[Ix * BaseDim + Iz] = Terrain.Base(X0 + Ix - 1, Z0 + Iz - 1);
		}
	}

	auto BaseAt = [&BaseGrid, BaseDim](int32 Ix, int32 Iz) -> float
	{
		const int32 ClampedIx = FMath::Clamp(Ix, 0, BaseDim - 1);
		const int32 ClampedIz = FMath::Clamp(Iz, 0, BaseDim - 1);
		return BaseGrid[ClampedIx * BaseDim + ClampedIz];
	};

	// --- columns with a one-voxel border so faces on the chunk boundary see the real neighbour voxel.
	const int32 ColDim = N + 2;
	TArray<FCubeColumn> Columns;
	Columns.SetNum(ColDim * ColDim);
	Out.Columns = N * N;
	Out.OpenCaves = 0;

	int32 MinBottom = MAX_int32;
	int32 MaxTop = MIN_int32;
	int32 MinSurface = MAX_int32;
	int32 MaxSurface = MIN_int32;

	for (int32 Ix = 0; Ix < ColDim; ++Ix)
	{
		const int32 X = X0 + Ix - 1;
		for (int32 Iz = 0; Iz < ColDim; ++Iz)
		{
			const int32 Z = Z0 + Iz - 1;
			const float BaseValue = BaseAt(Ix, Iz);
			const bool bSteep = FMath::Abs(BaseValue - BaseAt(Ix + 1, Iz)) > 0.3f
				|| FMath::Abs(BaseValue - BaseAt(Ix, Iz + 1)) > 0.3f;

			FCubeColumn& Column = Columns[Ix * ColDim + Iz];
			bool bCaveOpen = false;
			float CaveTop = 0.0f;
			float CaveBottom = 0.0f;
			Terrain.GenerateColumnVoxels(X, Z, BaseValue, bSteep, Column, bCaveOpen, CaveTop, CaveBottom);

			MinBottom = FMath::Min(MinBottom, Column.Bottom);
			MaxTop = FMath::Max(MaxTop, Column.TopStored());
			if (Ix > 0 && Ix <= N && Iz > 0 && Iz <= N)
			{
				MinSurface = FMath::Min(MinSurface, Column.Bottom);
				MaxSurface = FMath::Max(MaxSurface, Column.Bottom);
				if (bCaveOpen)
				{
					++Out.OpenCaves;
				}
			}
		}
	}

	if (MinBottom == MAX_int32)
	{
		return false;
	}

	Out.MinSurface = MinSurface;
	Out.MaxSurface = MaxSurface;
	Out.VoxelMinY = FMath::Clamp(MinBottom - 1, FCubeTerrainGenerator::MinVoxelY, FCubeTerrainGenerator::MaxVoxelY);
	Out.VoxelMaxY = FMath::Clamp(MaxTop + 2, Out.VoxelMinY + 1, FCubeTerrainGenerator::MaxVoxelY);

	// --- dense voxel grid (air above the band, solid below it: the mesher only emits visible faces).
	const int32 Dy = Out.VoxelMaxY - Out.VoxelMinY;
	TArray<uint32> Voxels;
	Voxels.SetNumUninitialized(ColDim * ColDim * Dy);

	for (int32 Ix = 0; Ix < ColDim; ++Ix)
	{
		for (int32 Iz = 0; Iz < ColDim; ++Iz)
		{
			const FCubeColumn& Column = Columns[Ix * ColDim + Iz];
			const int32 ColumnBase = (Ix * ColDim + Iz) * Dy;
			for (int32 Y = 0; Y < Dy; ++Y)
			{
				Voxels[ColumnBase + Y] = Column.Read(Out.VoxelMinY + Y);
			}
		}
	}

	uint64 Hash = 1469598103934665603ull;
	for (uint32 Word : Voxels)
	{
		Hash ^= static_cast<uint64>(Word);
		Hash *= 1099511628211ull;
	}
	Out.VoxelHash = Hash;

	// --- face emission
	const int32 MaxQuads = N * N * 16;
	Out.Opaque.Positions.Reserve(MaxQuads * 4);
	Out.Opaque.Normals.Reserve(MaxQuads * 4);
	Out.Opaque.Colors.Reserve(MaxQuads * 4);
	Out.Opaque.Triangles.Reserve(MaxQuads * 6);

	auto VoxelAt = [&Voxels, ColDim, Dy](int32 Ix, int32 Iz, int32 Y) -> uint32
	{
		if (Y < 0)
		{
			return CubeVoxel::DefaultSolid;
		}
		if (Y >= Dy)
		{
			return CubeVoxel::Air;
		}
		return Voxels[(Ix * ColDim + Iz) * Dy + Y];
	};

	for (int32 Ix = 1; Ix <= N; ++Ix)
	{
		for (int32 Iz = 1; Iz <= N; ++Iz)
		{
			const int32 WorldX = X0 + Ix - 1;
			const int32 WorldZ = Z0 + Iz - 1;
			for (int32 Y = 0; Y < Dy; ++Y)
			{
				const uint32 Voxel = Voxels[(Ix * ColDim + Iz) * Dy + Y];
				const bool bSolid = CubeVoxel::IsSolid(Voxel);
				const bool bWater = CubeVoxel::IsWater(Voxel);
				if (!bSolid && !bWater)
				{
					continue;
				}

				const int32 WorldY = Out.VoxelMinY + Y;
				const FColor VoxelColor = bWater
					? WaterColor
					: FColor(static_cast<uint8>(CubeVoxel::R(Voxel)), static_cast<uint8>(CubeVoxel::G(Voxel)),
						static_cast<uint8>(CubeVoxel::B(Voxel)), 255);

				for (int32 FaceIndex = 0; FaceIndex < FaceCount; ++FaceIndex)
				{
					const FFaceDef& Dir = FaceDirs[FaceIndex];
					const uint32 Neighbour = VoxelAt(Ix + Dir.Dx, Iz + Dir.Dz, Y + Dir.Dy);
					const bool bEmit = bSolid ? !CubeVoxel::IsSolid(Neighbour) : CubeVoxel::IsAir(Neighbour);
					if (!bEmit)
					{
						continue;
					}

					FVector Corners[4];
					for (int32 Corner = 0; Corner < 4; ++Corner)
					{
						const int32 Cx = WorldX + FaceCorners[FaceIndex][Corner][0];
						const int32 Cy = WorldY + FaceCorners[FaceIndex][Corner][1];
						const int32 Cz = WorldZ + FaceCorners[FaceIndex][Corner][2];
						Corners[Corner] = VoxelToLocal(Cx, Cy, Cz, X0, Z0);
					}

					// voxel x → UE X, voxel z → UE Y, voxel y → UE Z
					const FVector Normal(static_cast<double>(Dir.Dx), static_cast<double>(Dir.Dz), static_cast<double>(Dir.Dy));
					AppendQuad(bWater ? Out.Water : Out.Opaque, Corners, Normal, VoxelColor);
				}
			}
		}
	}

	Out.BuildMilliseconds = (FPlatformTime::Seconds() - StartTime) * 1000.0;
	return true;
}
