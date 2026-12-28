// CubeChunkActor.h — one streamed render chunk of the voxel world (one actor / one procedural mesh, never one actor
// per voxel).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/MeshComponent.h"
#include "CubeChunkMesher.h"
#include "CubeChunkActor.generated.h"

class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
struct FCubeTileBuffers;

enum class ECubeDistanceLayer : uint8 { Surface, Birch, Crown, Tufts };

// The simplified crown covers the whole tree before the source is retired.
// Both proxies use the same world-space root and scale, independent of chunks.
inline int32 CubeVisibleFaces(ECubeDistanceLayer Layer, int32 Faces, double Distance, double Scale)
{
	const double Switch = 2800. + 1200.*Scale;
	switch (Layer)
	{
	case ECubeDistanceLayer::Birch: return Distance < Switch ? Faces : 0;
	case ECubeDistanceLayer::Crown:
		return FMath::RoundToInt(Faces * FMath::SmoothStep(Switch-700., Switch, Distance));
	case ECubeDistanceLayer::Tufts:
		return FMath::RoundToInt(Faces * FMath::SmoothStep(2300., 4400., Distance));
	default: return Faces;
	}
}

/** Immutable render-only geometry shared by live proxies. Physics stays on the resident chunk. */
UCLASS(Transient)
class UCubeDetailComponent final : public UMeshComponent
{
	GENERATED_BODY()
public:
	static TSharedPtr<FCubeTileBuffers> Pack(const FCubeMeshSectionData& Mesh);
	TSharedPtr<FCubeTileBuffers> Buffers;
	ECubeDistanceLayer DistanceLayer = ECubeDistanceLayer::Surface;
	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
	virtual int32 GetNumMaterials() const override { return 1; }
	int32 VertexCount() const;
	int32 FaceCount() const;
};

// Resident chunks survive a console radius change. Keep their source models
// visible whenever the distant foliage layer is disabled.
struct FCubeMeadowLayers
{
	void AddTree(UCubeDetailComponent* Layer);
	void AddGrass(UInstancedStaticMeshComponent* Layer, int32 End);
	void SetHorizon(bool bEnabled);

private:
	bool bHorizon = false;
	TArray<TWeakObjectPtr<UCubeDetailComponent>> Trees;
	TMap<TWeakObjectPtr<UInstancedStaticMeshComponent>, int32> Grass;
};

UCLASS()
class CUBEGAME_API ACubeChunkActor : public AActor
{
	GENERATED_BODY()

public:
	ACubeChunkActor();
	FCubeMeadowLayers MeadowLayers;

	/** Uploads generated geometry. Opaque geometry is section 0, water is section 1; collision is optional per chunk. */
	void ApplyMesh(const FCubeChunkMeshData& Data, UMaterialInterface* OpaqueMaterial, UMaterialInterface* WaterMaterial,
		bool bCreateCollision = true);

	void ReleaseMesh();
	void ShowDetail(int32 TileIndex, TSharedPtr<FCubeTileBuffers> Buffers, UMaterialInterface* Material);
	void HideDetail(int32 TileIndex);
	bool HasDetail(int32 TileIndex) const { return Detail.Contains(TileIndex); }
	int32 GetDetailCount() const { return Detail.Num(); }

	FIntPoint GetChunkCoord() const { return ChunkCoord; }
	bool HasCollision() const { return bHasCollision; }
	int32 GetSubdiv() const { return Subdiv; }
	int32 GetVertexCount() const;
	int32 GetQuadCount() const { return QuadCount; }
	uint64 GetVoxelHash() const { return VoxelHash; }
	double GetBuildMilliseconds() const { return BuildMilliseconds; }
	int32 GetOpenCaves() const { return OpenCaves; }

private:
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> ProceduralMesh;

	UPROPERTY()
	TMap<int32, TObjectPtr<UCubeDetailComponent>> Detail;

	UPROPERTY()
	TMap<int32, TObjectPtr<UCubeDetailComponent>> Rock;

	int32 GroundSections = 0;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> AppliedOpaqueMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> AppliedWaterMaterial;

	FIntPoint ChunkCoord = FIntPoint::ZeroValue;
	int32 QuadCount = 0;
	int32 Subdiv = 0;
	uint64 VoxelHash = 0;
	double BuildMilliseconds = 0.0;
	int32 OpenCaves = 0;
	bool bHasCollision = false;
};
