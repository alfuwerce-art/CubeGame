#include "CubeDebugPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/FloatingPawnMovement.h"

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
