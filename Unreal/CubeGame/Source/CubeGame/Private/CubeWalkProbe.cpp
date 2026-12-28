#include "CubeWalkProbe.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "CubeChunkActor.h"
#include "CubeGameLog.h"
#include "CubeScaleReview.h"
#include "CubeWorldLayout.h"
#include "CubeWorldSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

bool ACubeWalkProbe::Requested()
{
	const TCHAR* Args = FCommandLine::Get();
	return FParse::Param(Args, TEXT("CubeMeadow")) &&
		(FParse::Param(Args, TEXT("CubeWalkTest")) || FParse::Param(Args, TEXT("CubeWalk"))) &&
		!FParse::Param(Args, TEXT("CubeTour")) && !FParse::Param(Args, TEXT("CubePlantTour")) &&
		!FParse::Param(Args, TEXT("CubeReviewFlight"));
}

ACubeWalkProbe::ACubeWalkProbe()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);
	auto* Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("WalkCamera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0,0,74));
	Camera->bUsePawnControlRotation = true;
	Camera->SetFieldOfView(85.f);
	bUseControllerRotationYaw = true;
	GetCharacterMovement()->MaxWalkSpeed = 220.f;
	GetCharacterMovement()->MaxStepHeight = 32.f;
	GetCharacterMovement()->SetWalkableFloorAngle(45.f);
}

void ACubeWalkProbe::BeginPlay()
{
	Super::BeginPlay();
	GetCharacterMovement()->DisableMovement();
	bAuto = FParse::Param(FCommandLine::Get(), TEXT("CubeWalkTest"));
	Started = FPlatformTime::Seconds();
	const auto Plot = CubeScaleReview::Origin();
	const FVector2D Offset(Plot.X*100., Plot.Y*100.);
	Route = {Offset + FVector2D(300,900), Offset + FVector2D(4000,900),
		Offset + FVector2D(4000,2000), Offset + FVector2D(300,2000)};
}

void ACubeWalkProbe::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bFinished) return;
	auto* Player = Cast<APlayerController>(GetController());
	auto* WorldGen = GetWorld()->GetSubsystem<UCubeWorldSubsystem>();
	const double Now = FPlatformTime::Seconds();
	if (bAuto && Now-Started > 180) return Finish(false, TEXT("timeout"));
	if (!Player || !WorldGen || !WorldGen->GetGenerator() || !WorldGen->GetChunkCount()) return;
	auto* Move = GetCharacterMovement();
	if (!bPositioned)
	{
		// Prime the chosen site after the subsystem has set the initial spawn.
		// No position writes after this one, even when crossing chunk seams.
		const auto& Gen = *WorldGen->GetGenerator();
		const double Z = Gen.TotalHeight(CubeWorldLayout::StartVoxel + Route[0].X/100.,
			CubeWorldLayout::StartVoxel + Route[0].Y/100.)*100. + 365.;
		SetActorLocation(FVector(Route[0],Z), false, nullptr, ETeleportType::TeleportPhysics);
		Player->SetControlRotation(FRotator(-7,0,0));
		bPositioned = true;
		return;
	}
	const FVector Here = GetActorLocation();
	if (!bLanded)
	{
		if (Move->MovementMode == MOVE_None)
		{
			if (WorldGen->GetPendingBuildCount() || WorldGen->GetChunkCount() < 1) return;
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(CubeWalkFloor), false, this);
			if (!GetWorld()->LineTraceSingleByChannel(Hit, Here, Here-FVector(0,0,400), ECC_WorldStatic, Params)
				|| !Cast<ACubeChunkActor>(Hit.GetActor())) return;
			Move->SetMovementMode(MOVE_Falling);
			return;
		}
		if (!Move->IsMovingOnGround() || !Cast<ACubeChunkActor>(Move->CurrentFloor.HitResult.GetActor())) return;
		bLanded = true;
		Previous = Here;
		Lowest = Highest = Here.Z;
		LastTime = LastProgress = Now;
		Goal = 1;
		UE_LOG(LogCubeWorld, Log, TEXT("CUBE_WALK_START auto=%d slope=%d location=%s speed=%.0f"),
			bAuto, CubeScaleReview::Uphill(), *Here.ToString(), Move->MaxWalkSpeed);
	}
	if (!bAuto)
	{
		float DX, DY;
		Player->GetInputMouseDelta(DX,DY);
		FRotator View = Player->GetControlRotation();
		View.Yaw += DX*.13;
		View.Pitch = FMath::Clamp(FRotator::NormalizeAxis(View.Pitch) - DY*.13, -80., 80.);
		Player->SetControlRotation(View);
		const FVector Fwd = FRotator(0,View.Yaw,0).Vector();
		AddMovementInput(Fwd, int(Player->IsInputKeyDown(EKeys::W)) - int(Player->IsInputKeyDown(EKeys::S)));
		AddMovementInput(FVector::UpVector ^ Fwd, int(Player->IsInputKeyDown(EKeys::D)) - int(Player->IsInputKeyDown(EKeys::A)));
		return;
	}

	if (Lap > 0) Frames.Add(float((Now - LastTime)*1000.));
	LastTime = Now;
	const double PrevX = Previous.X;
	Travel += FVector::Dist2D(Here, Previous);
	Lowest = FMath::Min(Lowest, Here.Z);
	Highest = FMath::Max(Highest, Here.Z);
	auto Chunk = [](double P) { return FMath::FloorToInt(P / 1600.); };
	if (Chunk(Here.X) != Chunk(Previous.X) || Chunk(Here.Y) != Chunk(Previous.Y)) ++Crossings;
	Previous = Here;
	if (!Move->IsMovingOnGround()) ++AirFrames;
	else if (!Move->CurrentFloor.IsWalkableFloor() || !Cast<ACubeChunkActor>(Move->CurrentFloor.HitResult.GetActor())) ++LostFloor;
	const FVector2D To = Route[Goal] - FVector2D(Here);
	const double Distance = To.Size();
	if (Distance < Best - 3.) { Best = Distance; LastProgress = Now; }
	if (Now - LastProgress > 3.) return Finish(false, TEXT("blocked"));
	if (Distance < 18.)
	{
		if (Goal == 0)
		{
			++Lap;
			UE_LOG(LogCubeWorld, Log, TEXT("CUBE_WALK_LAP lap=%d travel_m=%.2f crossings=%d air=%d lost=%d ram_mib=%.0f"),
				Lap, Travel*.01, Crossings, AirFrames, LostFloor, FPlatformMemory::GetStats().UsedPhysical / 1048576.);
			if (Lap >= 2) return Finish(AirFrames == 0 && LostFloor == 0 && Crossings >= 12, TEXT("route_end"));
		}
		Goal = (Goal+1)%Route.Num();
		Best = 1.e9;
		LastProgress = Now;
		return;
	}
	if (!Lap && FParse::Param(FCommandLine::Get(), TEXT("CubeWalkShots")) && Goal == 1)
	{
		const double Boundary = Route[0].X + 1300.;
		if (PrevX < Boundary-12 && Here.X >= Boundary-12) WorldGen->TakeScreenshot(TEXT("walk_before"));
		if (PrevX < Boundary+12 && Here.X >= Boundary+12) WorldGen->TakeScreenshot(TEXT("walk_after"));
	}
	const FVector Dir = FVector(To.GetSafeNormal(),0);
	FRotator View = Dir.Rotation();
	View.Pitch = -7;
	Player->SetControlRotation(FMath::RInterpConstantTo(Player->GetControlRotation(), View, DeltaSeconds, 160.f));
	AddMovementInput(Dir);
}

void ACubeWalkProbe::Finish(bool bSuccess, const TCHAR* Reason)
{
	bFinished = true;
	Frames.Sort();
	double Sum = 0;
	for (float T : Frames) Sum += T;
	const int32 N = Frames.Num();
	UE_LOG(LogCubeWorld, Log, TEXT("CUBE_WALK_RESULT pass=%d reason=%s laps=%d travel_m=%.2f height_range_m=%.2f crossings=%d air=%d lost=%d frames=%d avg_ms=%.2f p95_ms=%.2f max_ms=%.2f location=%s"),
		bSuccess, Reason, Lap, Travel*.01, (Highest-Lowest)*.01, Crossings, AirFrames, LostFloor, N,
		N ? Sum/N : 0., N ? Frames[FMath::CeilToInt(.95*N)-1] : 0.f, N ? Frames.Last() : 0.f, *GetActorLocation().ToString());
	if (auto* S = GetWorld()->GetSubsystem<UCubeWorldSubsystem>()) S->LogStats(TEXT("walk_end"));
	if (GEngine) GEngine->Exec(GetWorld(), TEXT("Quit"));
}
