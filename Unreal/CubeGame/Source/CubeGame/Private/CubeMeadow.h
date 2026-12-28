#pragma once

#include "CoreMinimal.h"

class ACubeChunkActor;
class FCubeTerrainGenerator;
class UStaticMesh;
struct FCubeChunkMeshData;

namespace CubeMeadow
{
	constexpr int32 BaseSubdiv = 10;

	struct FBatch
	{
		static constexpr int32 Count = 18;
		static constexpr int32 WheatCount = 8;
		TArray<FTransform> Wheat[WheatCount];
		UStaticMesh* Meshes[Count] = {};
		TArray<FTransform> Instances[Count];
		TArray<FTransform> Trees;
		double ScatterMs = 0;
		bool Load();
		int32 Attach(AActor* Bed, bool bLog) const;
	};

	void Scatter(FBatch& Batch, const FCubeChunkMeshData& Data, int32 Seed, int32 Ring, TArray<FTransform>& Trees,
		const FCubeTerrainGenerator* Horizon = nullptr);
	void Prepare(FCubeChunkMeshData& Data, int32 Seed);
	void Populate(ACubeChunkActor& Chunk, const FCubeChunkMeshData& Data, int32 Ring);
}
