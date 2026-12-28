// CubeChunkMesher.h — turns generated terrain columns into chunk render geometry.
//
// The mesher is pure (no UObject, no world): it is safe to run on any worker thread and therefore callable from an
// async build task. Geometry is emitted per render voxel face with flat per-voxel vertex colours (the CubeGame
// voxel-pixel look: colours come from the ported block palette, not from a placeholder texture). Water goes into a
// second buffer so it can use a translucent material.
//
// Render grid: one chunk always covers 16 × 16 native voxels (16 m), subdivided into FineN = 16 × Subdiv render voxels
// per edge (Subdiv 1 → 100 uu, 2 → 50 uu, 4 → 25 uu). The macro generator (climate, base height, mountains, caves)
// stays native; the fine grid samples a continuous height field (bilinear macro + relief) and recolours every render
// voxel. Border columns are generated from world coordinates only, so neighbouring chunks always meet without gaps.
#pragma once

#include "CoreMinimal.h"
#include "CubeWorldExtension.h"

class FCubeTerrainGenerator;
struct FCubeTileBuffers;
namespace CubeMeadow { struct FBatch; }

/** Two triangles per face. Meadow surfaces share coplanar vertices. */
struct FCubeMeshSectionData
{
	TArray<FVector> Positions;
	TArray<FVector> Normals;
	TArray<FColor> Colors;
	TArray<int32> Triangles;

	void Reset()
	{
		Positions.Reset();
		Normals.Reset();
		Colors.Reset();
		Triangles.Reset();
	}

	int32 NumQuads() const { return Triangles.Num() / 6; }

	int32 NumBytes() const
	{
		return Positions.Num() * static_cast<int32>(sizeof(FVector))
			+ Normals.Num() * static_cast<int32>(sizeof(FVector))
			+ Colors.Num() * static_cast<int32>(sizeof(FColor))
			+ Triangles.Num() * static_cast<int32>(sizeof(int32));
	}
};

struct FCubeChunkMeshData
{
	static constexpr int32 TileMeters = 4;
	static constexpr int32 TilesPerEdge = 4;
	// Shared-vertex surface sections stay resident while the camera crosses a tile.
	TArray<FCubeMeshSectionData> GroundTiles;
	TMap<int32, TSharedPtr<FCubeTileBuffers>> RockBuffers;
	TSharedPtr<CubeMeadow::FBatch> Plants;
	// Metre lattice with one sample of padding. X = rock exposure, Y = grove, Z = moisture.
	TArray<FVector3f> Habitat;
	int32 HabitatStride = 0;
	FVector3f Site(double X, double Y) const
	{
		if (!HabitatStride) return FVector3f::ZeroVector;
		const int32 I = FMath::FloorToInt(X), J = FMath::FloorToInt(Y);
		const int32 A = (I+1)*HabitatStride + J+1;
		const float U = float(X-I), V = float(Y-J);
		return FMath::Lerp(FMath::Lerp(Habitat[A], Habitat[A+HabitatStride], U),
			FMath::Lerp(Habitat[A+1], Habitat[A+HabitatStride+1], U), V);
	}
	int32 ChunkX = 0;
	int32 ChunkZ = 0;
	int32 VoxelSubdiv = 1;
	float PixelSizeUU = 100.0f;

	/** Render-voxel vertical band covered by the dense build grid (inclusive min, exclusive max). */
	int32 VoxelMinY = 0;
	int32 VoxelMaxY = 0;

	FCubeMeshSectionData Opaque;
	FCubeMeshSectionData Water;
	/** Top in render units (centimetres for GroundTiles), used to anchor plants. */
	TArray<int32> SurfaceTops;
	bool bPackedLinearColors = false;

	uint64 VoxelHash = 0;
	/** Render columns in the chunk (FineN²) and native columns remeshed for them (16²). */
	int32 Columns = 0;
	int32 NativeColumns = 0;
	int32 OpenCaves = 0;
	/** Solid render voxels with air directly below them (unsupported/floating); must be 0 for the first biome. */
	int32 FloatingVoxels = 0;
	/** Render-voxel surface range inside the chunk. */
	int32 MinSurface = 0;
	int32 MaxSurface = 0;
	double BuildMilliseconds = 0.0;

	int32 NumQuads() const
	{
		int32 Total = Opaque.NumQuads() + Water.NumQuads();
		for (const auto& Tile : GroundTiles) Total += Tile.NumQuads();
		return Total;
	}
	int32 NumVertices() const
	{
		int32 Total = Opaque.Positions.Num() + Water.Positions.Num();
		for (const auto& Tile : GroundTiles) Total += Tile.Positions.Num();
		return Total;
	}
	int32 NumBytes() const
	{
		int32 Total = Opaque.NumBytes() + Water.NumBytes() + SurfaceTops.Num() * static_cast<int32>(sizeof(int32));
		Total += Habitat.Num() * static_cast<int32>(sizeof(FVector3f));
		for (const auto& Tile : GroundTiles) Total += Tile.NumBytes();
		return Total;
	}
};

class FCubeChunkMesher
{
public:
	enum class EGrid : uint8 { Full, MeadowBase, DetailTile, Horizon };
	/**
	 * Builds the mesh of one render chunk. Returns false when the chunk is outside the world.
	 * EditSource is an optional overlay of world edits (future persistence hook); pass nullptr for pure generation.
	 */
	static bool Build(const FCubeTerrainGenerator& Terrain, int32 ChunkX, int32 ChunkZ, FCubeChunkMeshData& Out,
		const ICubeVoxelEditSource* EditSource = nullptr, bool bMeadow = false, EGrid Grid = EGrid::Full);

	/** Native-voxel origin of a chunk. */
	static FIntPoint ChunkOrigin(int32 ChunkX, int32 ChunkZ);
};
