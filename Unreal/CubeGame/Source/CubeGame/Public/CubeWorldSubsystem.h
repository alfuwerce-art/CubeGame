// CubeWorldSubsystem.h — streaming, chunk lifecycle and live diagnostics for the procedural world.
//
// Architecture (documented in docs/architecture/UE59_WORLD_RUNTIME.md):
//   * the world is generated chunk by chunk from (seed, chunk coordinate) only — no shared mutable generation state,
//     so chunks are independent, order-free and reproducible;
//   * chunk generation + meshing runs on worker threads (FAsyncTask-like TFuture on the thread pool), the game thread
//     only uploads finished meshes to procedural mesh components;
//   * one actor per 16×16-voxel chunk, one procedural mesh section for opaque voxels and one for water — never an actor
//     per voxel;
//   * the streaming radius, per-frame upload budget and async-build budget are explicit numbers so performance work
//     has a single place to change.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Async/Future.h"
#include "CubeChunkMesher.h"
#include "CubeTerrainGenerator.h"
#include "CubeWorldSubsystem.generated.h"

class ACubeChunkActor;
class FCubeHorizon;
struct FCubeTileBuffers;
class UMaterialInterface;
class APawn;

UCLASS()
class CUBEGAME_API UCubeWorldSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static constexpr int32 DefaultSeed = 20261125;
	static constexpr int32 DefaultStreamRadius = 6;
	/** Default render-voxel subdivision: 25 → 4 uu voxels (1/25 of a native metre). Owner approves the final size. */
	static constexpr int32 DefaultVoxelSubdiv = 25;
	static constexpr int32 MaxConcurrentBuilds = 4;
	static constexpr int32 MaxUploadsPerFrame = 8;
	static constexpr double DefaultUploadBudgetMs = 2.5;
	/** Chunks within this Chebyshev distance from the player chunk get cooked complex collision. */
	static constexpr int32 CollisionRadiusChunks = 1;
	/** Rough cap of streamed fine render columns at the automatic (non-explicit) radius. */
	static constexpr double MaxAutoStreamColumns = 420000.0;

	/** Automatic streaming radius for a subdivision: keeps streamed geometry/memory bounded at fine voxel sizes. */
	static int32 DefaultRadiusForSubdiv(int32 Subdiv);

	// --- UWorldSubsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// --- generation state
	int32 GetSeed() const { return Seed; }
	void SetSeed(int32 NewSeed);
	int32 GetRadius() const { return StreamRadius; }
	void SetRadius(int32 NewRadius);
	int32 GetChunkCount() const { return ChunkActors.Num(); }
	int32 GetPendingBuildCount() const { return PendingBuilds.Num() + HorizonPending + PendingDetail.Num() + (bMeadow && !bDetailReady ? 1 : 0); }
	int64 GetTotalVertices() const;
	int64 GetTotalQuads() const;
	int32 GetBuiltThisSession() const { return BuiltChunks; }
	double GetAverageBuildMilliseconds() const;

	// --- render-voxel size
	int32 GetVoxelSubdiv() const { return VoxelSubdiv; }
	float GetVoxelSizeUU() const { return CubeWorldLayout::PixelSizeUU(VoxelSubdiv); }
	/** Switches the render-voxel subdivision (1..64 → 100..1.5625 uu) and restreams the world. */
	void SetVoxelSubdiv(int32 NewSubdiv);
	/** Switches by voxel edge in Unreal units (100 / 50 / 25 / 12.5 / 10 / 8.33 / 5 / 4 / 3.33 / 2.5 ...); returns false for invalid sizes. */
	bool SetVoxelSizeUU(float SizeUU);

	FCubeTerrainGenerator* GetGenerator() const { return Generator.Get(); }

	// --- world <-> voxel space
	FVector VoxelToWorld(float VoxelX, float VoxelZ, float VoxelY) const;
	void TeleportToVoxel(float VoxelX, float VoxelZ, float HeightOffsetVoxels = 14.0f);
	FVector GetSpawnWorldLocation() const;
	FIntPoint GetPlayerChunk() const { return LastPlayerChunk; }

	// --- diagnostics
	void LogStats(const FString& Reason);
	FString GetStatusText() const;
	uint64 ComputeChunkHash(int32 ChunkX, int32 ChunkZ, int32& OutQuads, int32& OutVertices) const;
	void RunDeterminismCheck();
	FIntPoint ComputeReproChunk() const;

	/** Schedules the determinism check for the moment the streamed world has enough chunks uploaded. */
	void RequestDelayedDeterminismCheck();
	void TakeScreenshot(const FString& Label);

	/** Logs the active view (pawn, camera manager, view target, lights, one chunk's bounds) for visual debugging. */
	void LogViewDiagnostics(const TCHAR* Reason);
	void StartTour();
	bool IsTourActive() const { return bTourActive; }
	bool ShouldShowTourMannequins() const;

private:
	struct FPendingBuild
	{
		FIntPoint Coord = FIntPoint::ZeroValue;
		TFuture<FCubeChunkMeshData> Future;
	};

	struct FPendingPatch
	{
		FIntPoint Coord = FIntPoint::ZeroValue;
		int32 DetailSubdiv = 0;
		TFuture<TSharedPtr<FCubeTileBuffers>> Future;
	};

	void CreateGenerator();
	void WaitForPendingBuilds();
	void CleanupOrphanedBuilds();
	void DestroyAllChunks();
	void UpdateStreaming(const FIntPoint& PlayerChunk);
	void StartBuild(const FIntPoint& Coord);
	const FCubeTerrainGenerator& BaseTerrain() const;
	void PlaceBirch(ACubeChunkActor& Chunk, const FTransform& Pose);
	void EnsureBirch();
	void UpdateDetail(const FVector& Location);
	TArray<FPendingPatch> PendingDetail;
	TMap<FIntPoint, int32> VisibleDetail;
	TUniquePtr<FCubeTerrainGenerator> MidTerrain;
	uint64 NextBaseUpload = 0;
	bool bUploadedPerimeter = false;
	bool bDetailReady = false;
	double MaxDetailUploadMs = 0;
	int32 DetailUploads = 0;
	bool bMeadow = false;
	TUniquePtr<FCubeTerrainGenerator> FarTerrain;
	void UploadFinishedBuilds();
	void DestroyFarChunks(const FIntPoint& PlayerChunk);
	ACubeChunkActor* FindOrCreateChunkActor(const FIntPoint& Coord);
	void EnsureMaterials();
	APawn* GetPlayerPawn() const;
	FVector ChunkWorldLocation(const FIntPoint& Coord) const;
	void ApplySpawnIfNeeded(APawn* Pawn);
	void UpdateTour(float DeltaTime);
	void UpdateStatistics(float DeltaTime);

	/** Seed and streaming configuration. */
	int32 Seed = DefaultSeed;
	int32 StreamRadius = DefaultStreamRadius;
	bool bRadiusExplicit = false;
	int32 VoxelSubdiv = DefaultVoxelSubdiv;
	double UploadBudgetMs = DefaultUploadBudgetMs;

	TUniquePtr<FCubeTerrainGenerator> Generator;

	UPROPERTY()
	TMap<FIntPoint, TObjectPtr<ACubeChunkActor>> ChunkActors;

	TSharedPtr<FCubeTileBuffers> BirchGeometry;
	TSharedPtr<FCubeTileBuffers> DistantBirch;
	TSharedPtr<FCubeHorizon> Horizon;
	int32 HorizonPending = 0;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BirchMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> OpaqueMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> WaterMaterial;

	TArray<FPendingBuild> PendingBuilds;
	/** Builds dropped while still running (player moved away); kept alive so generator lifetime stays valid, never waited on in Tick. */
	TArray<TFuture<FCubeChunkMeshData>> OrphanedBuilds;
	TSet<FIntPoint> RequestedCoords;

	FIntPoint LastPlayerChunk = FIntPoint(TNumericLimits<int32>::Max(), TNumericLimits<int32>::Max());
	FIntPoint OriginChunk = FIntPoint::ZeroValue;
	bool bSpawnApplied = false;
	bool bGeneratorReady = false;
	bool bDelayedReproPending = false;

	// --- statistics
	double SmoothedFrameSeconds = 1.0 / 60.0;
	double StatsAccumulator = 0.0;
	double BuildMillisecondsTotal = 0.0;
	int32 BuiltChunks = 0;
	int32 UploadedChunksTotal = 0;
	double LastChunkWaitSeconds = 0.0;
	double StreamStartTime = 0.0;
	bool bStreamInitialized = false;
	double SessionStartTime = 0.0;
	int32 PeakChunkCount = 0;
	int64 PeakVertices = 0;
	int32 LastLoggedChunkCount = 0;
	int32 DiscardedBuilds = 0;
	double MaxFrameMs = 0.0;
	double WindowMaxFrameMs = 0.0;
	double MaxBuildMs = 0.0;
	double MaxUploadMs = 0.0;

	// --- automated screenshot tour
	bool bTourActive = false;
	bool bSuppressShots = false;
	int32 TourStopIndex = 0;
	double TourStopTime = 0.0;
	int32 TourShotsTaken = 0;
	FVector TourStopCameraLocation = FVector::ZeroVector;
	bool bTourStopCameraValid = false;
};
