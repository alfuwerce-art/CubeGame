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

/** One mesh buffer: 4 vertices / 2 triangles per visible voxel face. */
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

	int32 NumQuads() const { return Positions.Num() / 4; }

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
	int32 ChunkX = 0;
	int32 ChunkZ = 0;
	int32 VoxelSubdiv = 1;
	float PixelSizeUU = 100.0f;

	/** Render-voxel vertical band covered by the dense build grid (inclusive min, exclusive max). */
	int32 VoxelMinY = 0;
	int32 VoxelMaxY = 0;

	FCubeMeshSectionData Opaque;
	FCubeMeshSectionData Water;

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

	int32 NumQuads() const { return Opaque.NumQuads() + Water.NumQuads(); }
	int32 NumVertices() const { return Opaque.Positions.Num() + Water.Positions.Num(); }
	int32 NumBytes() const { return Opaque.NumBytes() + Water.NumBytes(); }
};

class FCubeChunkMesher
{
public:
	/**
	 * Builds the mesh of one render chunk. Returns false when the chunk is outside the world.
	 * EditSource is an optional overlay of world edits (future persistence hook); pass nullptr for pure generation.
	 */
	static bool Build(const FCubeTerrainGenerator& Terrain, int32 ChunkX, int32 ChunkZ, FCubeChunkMeshData& Out,
		const ICubeVoxelEditSource* EditSource = nullptr);

	/** Native-voxel origin of a chunk. */
	static FIntPoint ChunkOrigin(int32 ChunkX, int32 ChunkZ);
};
