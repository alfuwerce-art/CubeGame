// CubeWorldHud.h — on-screen diagnostics of the procedural world (seed, FPS, chunks, streaming state).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "CubeWorldHud.generated.h"

UCLASS()
class CUBEGAME_API ACubeWorldHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
};
