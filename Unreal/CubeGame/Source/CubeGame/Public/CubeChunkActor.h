// CubeChunkActor.h — one streamed render chunk of the voxel world (one actor / one procedural mesh, never one actor
// per voxel).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CubeChunkMesher.h"
#include "CubeChunkActor.generated.h"

class UProceduralMeshComponent;
class UMaterialInterface;

UCLASS()
class CUBEGAME_API ACubeChunkActor : public AActor
{
	GENERATED_BODY()

public:
	ACubeChunkActor();

	/** Uploads generated geometry. Opaque geometry is section 0, water is section 1; collision is optional per chunk. */
	void ApplyMesh(const FCubeChunkMeshData& Data, UMaterialInterface* OpaqueMaterial, UMaterialInterface* WaterMaterial,
		bool bCreateCollision = true);

	void ReleaseMesh();

	FIntPoint GetChunkCoord() const { return ChunkCoord; }
	bool HasCollision() const { return bHasCollision; }
	int32 GetVertexCount() const;
	int32 GetQuadCount() const { return QuadCount; }
	uint64 GetVoxelHash() const { return VoxelHash; }
	double GetBuildMilliseconds() const { return BuildMilliseconds; }
	int32 GetOpenCaves() const { return OpenCaves; }

private:
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> ProceduralMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> AppliedOpaqueMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> AppliedWaterMaterial;

	FIntPoint ChunkCoord = FIntPoint::ZeroValue;
	int32 QuadCount = 0;
	uint64 VoxelHash = 0;
	double BuildMilliseconds = 0.0;
	int32 OpenCaves = 0;
	bool bHasCollision = false;
};
