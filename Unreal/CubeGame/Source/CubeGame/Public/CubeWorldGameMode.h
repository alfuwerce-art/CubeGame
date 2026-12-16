// CubeWorldGameMode.h — game mode of the procedural world runtime (debug camera pawn + status HUD).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Engine/EngineTypes.h"
#include "CubeWorldGameMode.generated.h"

class ASkeletalMeshActor;

UCLASS()
class CUBEGAME_API ACubeWorldGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ACubeWorldGameMode();

	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	/** Forces a fully dynamic lighting setup (movable sun + real-time sky light + sky atmosphere) for the chunk world. */
	void EnsureLighting();

	/** Re-captures the real-time sky light once the sky atmosphere has rendered, so the ambient fill is not black. */
	void RecaptureSkyLight();

	/** Review mode (-CubeReview): spawns the unmodified voxel ElfRanger male/female mannequins as scale references. */
	void SetupReviewMannequin();
	void UpdateReview(float DeltaSeconds);
	FVector TerrainTopWorld(const FVector2D& XY);

	/** Review flight (-CubeReviewFlight): constant-speed terrain-following camera run that samples frame times while streaming. */
	void UpdateReviewFlight(float DeltaSeconds);

	/** Collision probe (-CubeCollisionTest): traces down under the player once the streamed chunks have settled. */
	void RunCollisionProbe();

	FTimerHandle SkyRecaptureTimer;
	FTimerHandle CollisionProbeTimer;
	int32 CollisionProbeAttempts = 0;

	// --- visual review presentation
	UPROPERTY()
	TObjectPtr<ASkeletalMeshActor> ReviewMannequinMale;

	UPROPERTY()
	TObjectPtr<ASkeletalMeshActor> ReviewMannequinFemale;

	float ReviewMaleFootZ = 0.0f;
	float ReviewFemaleFootZ = 0.0f;

	bool bReviewMode = false;
	bool bReviewMannequinPlaced = false;
	FVector2D ReviewMannequinXY = FVector2D::ZeroVector;
	int32 LastReviewSubdiv = 0;
	float LastReviewVoxelSize = 0.0f;
	bool bReviewRestoreCamera = false;
	FVector ReviewSavedCamLoc = FVector::ZeroVector;
	FRotator ReviewSavedCamRot = FRotator::ZeroRotator;
	double ReviewRestoreUntil = 0.0;
	double ReviewRestoreSettledTime = -1.0;

	bool bReviewFlight = false;
	bool bReviewFlightStarted = false;
	double ReviewFlightSeconds = 16.0;
	double ReviewFlightWarmupSeconds = 1.0;
	double ReviewFlightStartTime = 0.0;
	double ReviewFlightWarmupUntil = 0.0;
	double ReviewFlightLastTickTime = 0.0;
	FVector ReviewFlightOrigin = FVector::ZeroVector;
	FVector ReviewFlightDir = FVector(1.0, 0.0, 0.0);
	TArray<float> ReviewFlightFrameMs;
};
