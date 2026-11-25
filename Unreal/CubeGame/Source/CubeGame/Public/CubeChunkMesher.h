// CubeChunkMesher.h — turns generated voxel columns into chunk render geometry.
//
// The mesher is pure (no UObject, no world): it is safe to run on any worker thread and therefore callable from an
// async build task. Geometry is emitted per voxel face with flat per-voxel vertex colours (the CubeGame voxel-pixel
// look: colours come from the ported block palette, not from a placeholder texture). Water goes into a second buffer
// so it can use a translucent material.
#pragma once

#include "CoreMinimal.h"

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

	/** Voxel vertical band covered by the dense build grid (inclusive min, exclusive max). */
	int32 VoxelMinY = 0;
	int32 VoxelMaxY = 0;

	FCubeMeshSectionData Opaque;
	FCubeMeshSectionData Water;

	uint64 VoxelHash = 0;
	int32 Columns = 0;
	int32 OpenCaves = 0;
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
	/** Builds the mesh of one render chunk. Returns false when the chunk is outside the world. */
	static bool Build(const FCubeTerrainGenerator& Terrain, int32 ChunkX, int32 ChunkZ, FCubeChunkMeshData& Out);

	/** Voxel-space origin of a chunk. */
	static FIntPoint ChunkOrigin(int32 ChunkX, int32 ChunkZ);
};
