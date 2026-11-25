#include "CubeWorldHud.h"

#include "CubeWorldSubsystem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"

void ACubeWorldHUD::DrawHUD()
{
	Super::DrawHUD();

	if (!Canvas || !GEngine)
	{
		return;
	}

	const UWorld* World = GetWorld();
	const UCubeWorldSubsystem* Subsystem = World ? World->GetSubsystem<UCubeWorldSubsystem>() : nullptr;
	if (!Subsystem)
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

	const FString Help = TEXT("WASD fly  Q/E down/up  mouse look  Shift boost  ~ console: CubeWorld.Seed / CubeWorld.Radius / CubeWorld.Tour / CubeWorld.Repro");
	DrawText(Help, FLinearColor(0.75f, 0.85f, 0.95f, 0.9f), 24.0f, Canvas->ClipY - 40.0f, Font, 1.05f);
}
