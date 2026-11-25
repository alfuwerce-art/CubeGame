// CubeWorldGameMode.h — game mode of the procedural world runtime (debug camera pawn + status HUD).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Engine/EngineTypes.h"
#include "CubeWorldGameMode.generated.h"

UCLASS()
class CUBEGAME_API ACubeWorldGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ACubeWorldGameMode();

	virtual void StartPlay() override;

private:
	/** Forces a fully dynamic lighting setup (movable sun + real-time sky light + sky atmosphere) for the chunk world. */
	void EnsureLighting();

	/** Re-captures the real-time sky light once the sky atmosphere has rendered, so the ambient fill is not black. */
	void RecaptureSkyLight();

	FTimerHandle SkyRecaptureTimer;
};
