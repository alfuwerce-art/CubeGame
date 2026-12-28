#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "CubeTerrainGenerator.h"

class ACubeChunkActor;
class UCubeDetailComponent;
class UMaterialInterface;
struct FCubeTileBuffers;
struct FCubeMeshSectionData;

// Render-only coverage. No gameplay, collision, plant assets or edits on workers.
class FCubeHorizon
{
public:
	static constexpr int32 Radius = 10;
	static constexpr int32 Subdiv = 2;
	static bool Enabled();
	static FCubeMeshSectionData SimplifyTree(const FCubeMeshSectionData& Source);

	FCubeHorizon(int32 InSeed, bool bLandscape);
	~FCubeHorizon();
	void Update(UWorld* World, FIntPoint Center, const TMap<FIntPoint, TObjectPtr<ACubeChunkActor>>& Resident,
		UMaterialInterface* Ground, UMaterialInterface* Water, UMaterialInterface* Bark,
		const TSharedPtr<FCubeTileBuffers>& Birch);
	int32 Pending() const { return Queue.Num() + Jobs.Num(); }
	void Log(const TCHAR* Reason) const;

private:
	struct FReady
	{
		TSharedPtr<FCubeTileBuffers> Ground, Water, Tufts;
		TArray<FTransform> Trees;
	};
	struct FCell
	{
		TArray<TWeakObjectPtr<UCubeDetailComponent>, TInlineAllocator<5>> Parts;
		bool bShown = false;
		int32 TreeCount = 0;
	};
	FReady Build(FIntPoint Coord) const;
	void Recenter(FIntPoint Center);

	int32 Seed;
	FCubeTerrainGenerator Terrain;
	TWeakObjectPtr<AActor> Owner;
	FIntPoint LastCenter{MAX_int32, MAX_int32};
	TMap<FIntPoint, FCell> Cells;
	TArray<FIntPoint> Queue;
	TMap<FIntPoint, TFuture<FReady>> Jobs;
	int32 Built = 0;
	double MaxMs = 0;
};
