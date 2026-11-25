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
class UMaterialInterface;
class APawn;

UCLASS()
class CUBEGAME_API UCubeWorldSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static constexpr int32 DefaultSeed = 20261125;
	static constexpr int32 DefaultStreamRadius = 6;
	static constexpr int32 MaxConcurrentBuilds = 4;
	static constexpr int32 MaxUploadsPerFrame = 4;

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
	int32 GetPendingBuildCount() const { return PendingBuilds.Num(); }
	int64 GetTotalVertices() const;
	int64 GetTotalQuads() const;
	int32 GetBuiltThisSession() const { return BuiltChunks; }
	double GetAverageBuildMilliseconds() const;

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

	/** Schedules the determinism check for the moment the streamed world has enough chunks uploaded. */
	void RequestDelayedDeterminismCheck();
	void TakeScreenshot(const FString& Label);

	/** Logs the active view (pawn, camera manager, view target, lights, one chunk's bounds) for visual debugging. */
	void LogViewDiagnostics(const TCHAR* Reason);
	void StartTour();
	bool IsTourActive() const { return bTourActive; }

private:
	struct FPendingBuild
	{
		FIntPoint Coord = FIntPoint::ZeroValue;
		TFuture<FCubeChunkMeshData> Future;
	};

	void CreateGenerator();
	void WaitForPendingBuilds();
	void UpdateStreaming(const FIntPoint& PlayerChunk);
	void StartBuild(const FIntPoint& Coord);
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

	TUniquePtr<FCubeTerrainGenerator> Generator;

	UPROPERTY()
	TMap<FIntPoint, TObjectPtr<ACubeChunkActor>> ChunkActors;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> OpaqueMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> WaterMaterial;

	TArray<FPendingBuild> PendingBuilds;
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

	// --- automated screenshot tour
	bool bTourActive = false;
	int32 TourStopIndex = 0;
	double TourStopTime = 0.0;
	int32 TourShotsTaken = 0;
};
