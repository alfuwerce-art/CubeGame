// CubeConsole.cpp — console commands of the procedural world runtime (diagnostics, seed experiments, screenshots).
#include "CubeGameLog.h"
#include "CubeDebugPawn.h"
#include "CubeWorldSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

namespace
{
	UCubeWorldSubsystem* GetSubsystem(UWorld* World)
	{
		return World ? World->GetSubsystem<UCubeWorldSubsystem>() : nullptr;
	}

	void ConsoleSeed(const TArray<FString>& Args, UWorld* World)
	{
		UCubeWorldSubsystem* Subsystem = GetSubsystem(World);
		if (!Subsystem)
		{
			return;
		}

		if (Args.Num() == 0)
		{
			UE_LOG(LogCubeWorld, Display, TEXT("CUBE_CMD seed=%d radius=%d chunks=%d"), Subsystem->GetSeed(), Subsystem->GetRadius(), Subsystem->GetChunkCount());
			return;
		}

		Subsystem->SetSeed(FCString::Atoi(*Args[0]));
	}

	void ConsoleRadius(const TArray<FString>& Args, UWorld* World)
	{
		UCubeWorldSubsystem* Subsystem = GetSubsystem(World);
		if (!Subsystem || Args.Num() == 0)
		{
			return;
		}

		Subsystem->SetRadius(FCString::Atoi(*Args[0]));
	}

	void ConsoleGoto(const TArray<FString>& Args, UWorld* World)
	{
		UCubeWorldSubsystem* Subsystem = GetSubsystem(World);
		if (!Subsystem || Args.Num() < 2)
		{
			return;
		}

		const float X = FCString::Atof(*Args[0]);
		const float Z = FCString::Atof(*Args[1]);
		const float Height = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 20.0f;
		Subsystem->TeleportToVoxel(X, Z, Height);
	}

	void ConsoleStats(const TArray<FString>& Args, UWorld* World)
	{
		if (UCubeWorldSubsystem* Subsystem = GetSubsystem(World))
		{
			Subsystem->LogStats(TEXT("console"));
		}
	}

	void ConsoleRepro(const TArray<FString>& Args, UWorld* World)
	{
		if (UCubeWorldSubsystem* Subsystem = GetSubsystem(World))
		{
			Subsystem->RunDeterminismCheck();
		}
	}

	void ConsoleShot(const TArray<FString>& Args, UWorld* World)
	{
		if (UCubeWorldSubsystem* Subsystem = GetSubsystem(World))
		{
			Subsystem->TakeScreenshot(Args.Num() > 0 ? Args[0] : TEXT("manual"));
		}
	}

	void ConsoleTour(const TArray<FString>& Args, UWorld* World)
	{
		if (UCubeWorldSubsystem* Subsystem = GetSubsystem(World))
		{
			Subsystem->StartTour();
		}
	}

	void ConsoleVoxelSize(const TArray<FString>& Args, UWorld* World)
	{
		UCubeWorldSubsystem* Subsystem = GetSubsystem(World);
		if (!Subsystem)
		{
			return;
		}

		if (Args.Num() == 0)
		{
			UE_LOG(LogCubeWorld, Display, TEXT("CUBE_CMD voxel_uu=%.2f subdiv=%d supported=100,50,25,12.5,10,8.33,5,4,3.33,2.5,2,1.5625"), Subsystem->GetVoxelSizeUU(), Subsystem->GetVoxelSubdiv());
			return;
		}

		Subsystem->SetVoxelSizeUU(FCString::Atof(*Args[0]));
	}

	void ConsoleSpeed(const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() == 0)
		{
			return;
		}

		if (APlayerController* Controller = World->GetFirstPlayerController())
		{
			if (ACubeDebugPawn* CubePawn = Cast<ACubeDebugPawn>(Controller->GetPawn()))
			{
				CubePawn->SetFlySpeed(FCString::Atof(*Args[0]));
			}
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GCubeWorldSeed(
		TEXT("CubeWorld.Seed"),
		TEXT("CubeWorld.Seed [value] — print or set the world seed (regenerates the streamed world)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ConsoleSeed));

	FAutoConsoleCommandWithWorldAndArgs GCubeWorldRadius(
		TEXT("CubeWorld.Radius"),
		TEXT("CubeWorld.Radius <chunks> — set the streaming radius in chunks (1..24)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ConsoleRadius));

	FAutoConsoleCommandWithWorldAndArgs GCubeWorldGoto(
		TEXT("CubeWorld.Goto"),
		TEXT("CubeWorld.Goto <voxelX> <voxelZ> [heightAboveSurface] — move the inspection pawn to a voxel coordinate."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ConsoleGoto));

	FAutoConsoleCommandWithWorldAndArgs GCubeWorldStats(
		TEXT("CubeWorld.Stats"),
		TEXT("CubeWorld.Stats — log chunk/streaming/performance counters."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ConsoleStats));

	FAutoConsoleCommandWithWorldAndArgs GCubeWorldRepro(
		TEXT("CubeWorld.Repro"),
		TEXT("CubeWorld.Repro — determinism self-check: same seed twice, different seed once."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ConsoleRepro));

	FAutoConsoleCommandWithWorldAndArgs GCubeWorldShot(
		TEXT("CubeWorld.Shot"),
		TEXT("CubeWorld.Shot [label] — capture a 1600x900 screenshot of the generated world."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ConsoleShot));

	FAutoConsoleCommandWithWorldAndArgs GCubeWorldTour(
		TEXT("CubeWorld.Tour"),
		TEXT("CubeWorld.Tour — fly the inspection camera through the tour stops and capture screenshots."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ConsoleTour));

	FAutoConsoleCommandWithWorldAndArgs GCubeWorldVoxelSize(
		TEXT("CubeWorld.VoxelSize"),
		TEXT("CubeWorld.VoxelSize [100|50|25|12.5|10|8.33|5|4|3.33|2.5|2|1.5625] — print or set the render-voxel edge in Unreal units (restreams the world)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ConsoleVoxelSize));

	FAutoConsoleCommandWithWorldAndArgs GCubeWorldSpeed(
		TEXT("CubeWorld.Speed"),
		TEXT("CubeWorld.Speed <uu/s> — set the inspection pawn fly speed."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ConsoleSpeed));
}
