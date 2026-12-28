#include "CubeWorldHud.h"
#include "CubeScaleReview.h"

#include "CubeWorldSubsystem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void ACubeWorldHUD::DrawHUD()
{
	Super::DrawHUD();

	if (!Canvas || !GEngine)
	{
		return;
	}

	const UWorld* World = GetWorld();
	const UCubeWorldSubsystem* Subsystem = World ? World->GetSubsystem<UCubeWorldSubsystem>() : nullptr;
	if (!Subsystem || (Subsystem->IsTourActive() && (CubeScaleReview::Enabled() || FParse::Param(FCommandLine::Get(), TEXT("CubeSurfaceTour")))))
	{
		return;
	}

	UFont* Font = GEngine->GetSmallFont();
	if (!Font)
	{
		return;
	}

	const FString Status = Subsystem->GetStatusText();
	float Y = 24.0f;
	TArray<FString> Lines;
	Status.ParseIntoArray(Lines, TEXT("\n"), true);
	for (const FString& Line : Lines)
	{
		DrawText(Line, FLinearColor(0.95f, 0.98f, 1.0f, 1.0f), 24.0f, Y, Font, 1.15f);
		Y += 18.0f;
	}

	const FString Help = TEXT("WASD fly  Q/E down/up  mouse look  Shift boost  ~ console: CubeWorld.Seed / CubeWorld.Radius / CubeWorld.VoxelSize / CubeWorld.Tour / CubeWorld.Repro");
	DrawText(Help, FLinearColor(0.75f, 0.85f, 0.95f, 0.9f), 24.0f, Canvas->ClipY - 40.0f, Font, 1.05f);

	if (FParse::Param(FCommandLine::Get(), TEXT("CubeReview")))
	{
		const FString ReviewLine = TEXT("REVIEW: 1 = 100 uu   2 = 50 uu   3 = 25 uu   4 = 12.5 uu   5 = 10 uu   6 = 8.33 uu   7 = 5 uu   8 = 4 uu   9 = 3.33 uu   0 = 2.5 uu   mannequins = voxel male + female (idle)");
		DrawText(ReviewLine, FLinearColor(1.0f, 0.9f, 0.45f, 1.0f), 24.0f, Canvas->ClipY - 62.0f, Font, 1.1f);
	}
}
