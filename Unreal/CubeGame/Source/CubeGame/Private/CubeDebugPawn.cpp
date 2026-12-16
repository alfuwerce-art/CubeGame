#include "CubeDebugPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "CubeGameLog.h"
#include "CubeWorldSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/FloatingPawnMovement.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

ACubeDebugPawn::ACubeDebugPawn()
{
	PrimaryActorTick.bCanEverTick = true;

	CollisionComponent = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Collision"));
	CollisionComponent->InitCapsuleSize(35.0f, 88.0f);
	CollisionComponent->SetCollisionProfileName(UCollisionProfile::Pawn_ProfileName);
	CollisionComponent->SetShouldUpdatePhysicsVolume(true);
	CollisionComponent->SetCanEverAffectNavigation(false);
	RootComponent = CollisionComponent;

	CameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	CameraComponent->SetupAttachment(RootComponent);
	CameraComponent->SetRelativeLocation(FVector(0.0f, 0.0f, 60.0f));
	CameraComponent->bUsePawnControlRotation = true;
	CameraComponent->SetFieldOfView(95.0f);

	MovementComponent = CreateDefaultSubobject<UFloatingPawnMovement>(TEXT("Movement"));
	MovementComponent->UpdatedComponent = CollisionComponent;
	MovementComponent->MaxSpeed = FlySpeed;
	MovementComponent->Acceleration = 8000.0f;
	MovementComponent->Deceleration = 8000.0f;

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = true;
	bUseControllerRotationRoll = false;
	BaseEyeHeight = 60.0f;
}

void ACubeDebugPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Review shortcuts 1..0 switch the render-voxel size live (100 / 50 / 25 / 12.5 / 10 / 8.33 / 5 / 4 / 3.33 / 2.5 uu).
	if (APlayerController* PlayerController = Cast<APlayerController>(GetController()))
	{
		UWorld* World = GetWorld();
		UCubeWorldSubsystem* Subsystem = World ? World->GetSubsystem<UCubeWorldSubsystem>() : nullptr;
		if (Subsystem && !Subsystem->IsTourActive())
		{
			float RequestedSize = 0.0f;
			if (PlayerController->WasInputKeyJustPressed(EKeys::One) || PlayerController->WasInputKeyJustPressed(EKeys::NumPadOne))
			{
				RequestedSize = 100.0f;
			}
			else if (PlayerController->WasInputKeyJustPressed(EKeys::Two) || PlayerController->WasInputKeyJustPressed(EKeys::NumPadTwo))
			{
				RequestedSize = 50.0f;
			}
			else if (PlayerController->WasInputKeyJustPressed(EKeys::Three) || PlayerController->WasInputKeyJustPressed(EKeys::NumPadThree))
			{
				RequestedSize = 25.0f;
			}
			else if (PlayerController->WasInputKeyJustPressed(EKeys::Four) || PlayerController->WasInputKeyJustPressed(EKeys::NumPadFour))
			{
				RequestedSize = 12.5f;
			}
			else if (PlayerController->WasInputKeyJustPressed(EKeys::Five) || PlayerController->WasInputKeyJustPressed(EKeys::NumPadFive))
			{
				RequestedSize = 10.0f;
			}
			else if (PlayerController->WasInputKeyJustPressed(EKeys::Six) || PlayerController->WasInputKeyJustPressed(EKeys::NumPadSix))
			{
				RequestedSize = 8.3333f;
			}
			else if (PlayerController->WasInputKeyJustPressed(EKeys::Seven) || PlayerController->WasInputKeyJustPressed(EKeys::NumPadSeven))
			{
				RequestedSize = 5.0f;
			}
			else if (PlayerController->WasInputKeyJustPressed(EKeys::Eight) || PlayerController->WasInputKeyJustPressed(EKeys::NumPadEight))
			{
				RequestedSize = 4.0f;
			}
			else if (PlayerController->WasInputKeyJustPressed(EKeys::Nine) || PlayerController->WasInputKeyJustPressed(EKeys::NumPadNine))
			{
				RequestedSize = 100.0f / 30.0f;
			}
			else if (PlayerController->WasInputKeyJustPressed(EKeys::Zero) || PlayerController->WasInputKeyJustPressed(EKeys::NumPadZero))
			{
				RequestedSize = 2.5f;
			}
			if (RequestedSize > 0.0f && Subsystem->SetVoxelSizeUU(RequestedSize))
			{
				UE_LOG(LogCubeWorld, Log, TEXT("CUBE_REVIEW_KEY requested_uu=%.2f active_uu=%.2f subdiv=%d"), RequestedSize, Subsystem->GetVoxelSizeUU(), Subsystem->GetVoxelSubdiv());
			}
		}
	}
}

void ACubeDebugPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	PlayerInputComponent->BindAxis(TEXT("MoveForward"), this, &ACubeDebugPawn::MoveForward);
	PlayerInputComponent->BindAxis(TEXT("MoveRight"), this, &ACubeDebugPawn::MoveRight);
	PlayerInputComponent->BindAxis(TEXT("MoveUp"), this, &ACubeDebugPawn::MoveUp);
	PlayerInputComponent->BindAxis(TEXT("Turn"), this, &ACubeDebugPawn::Turn);
	PlayerInputComponent->BindAxis(TEXT("LookUp"), this, &ACubeDebugPawn::LookUp);
	PlayerInputComponent->BindAction(TEXT("SpeedBoost"), IE_Pressed, this, &ACubeDebugPawn::SpeedUpPressed);
	PlayerInputComponent->BindAction(TEXT("SpeedBoost"), IE_Released, this, &ACubeDebugPawn::SpeedUpReleased);
}

void ACubeDebugPawn::SetFlySpeed(float NewSpeed)
{
	FlySpeed = FMath::Max(100.0f, NewSpeed);
	BoostedFlySpeed = FlySpeed * 4.0f;
	if (MovementComponent)
	{
		MovementComponent->MaxSpeed = bBoost ? BoostedFlySpeed : FlySpeed;
	}
}

void ACubeDebugPawn::MoveForward(float Value)
{
	if (FMath::Abs(Value) > KINDA_SMALL_NUMBER && Controller)
	{
		const FRotator Rotation = Controller->GetControlRotation();
		const FVector Direction = FRotationMatrix(FRotator(0.0f, Rotation.Yaw, 0.0f)).GetUnitAxis(EAxis::X);
		AddMovementInput(Direction, Value);
	}
}

void ACubeDebugPawn::MoveRight(float Value)
{
	if (FMath::Abs(Value) > KINDA_SMALL_NUMBER && Controller)
	{
		const FRotator Rotation = Controller->GetControlRotation();
		const FVector Direction = FRotationMatrix(FRotator(0.0f, Rotation.Yaw, 0.0f)).GetUnitAxis(EAxis::Y);
		AddMovementInput(Direction, Value);
	}
}

void ACubeDebugPawn::MoveUp(float Value)
{
	if (FMath::Abs(Value) > KINDA_SMALL_NUMBER)
	{
		AddMovementInput(FVector::UpVector, Value);
	}
}

void ACubeDebugPawn::Turn(float Value)
{
	AddControllerYawInput(Value);
}

void ACubeDebugPawn::LookUp(float Value)
{
	AddControllerPitchInput(Value);
}

void ACubeDebugPawn::SpeedUpPressed()
{
	bBoost = true;
	if (MovementComponent)
	{
		MovementComponent->MaxSpeed = BoostedFlySpeed;
	}
}

void ACubeDebugPawn::SpeedUpReleased()
{
	bBoost = false;
	if (MovementComponent)
	{
		MovementComponent->MaxSpeed = FlySpeed;
	}
}
