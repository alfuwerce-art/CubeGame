// CubeDebugPawn.h — temporary camera pawn used to move through and inspect the generated world.
// It is a debug/inspection vehicle only: the game character system is a separate, approved piece of work.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "CubeDebugPawn.generated.h"

class UCameraComponent;
class UCapsuleComponent;
class UFloatingPawnMovement;

UCLASS()
class CUBEGAME_API ACubeDebugPawn : public APawn
{
	GENERATED_BODY()

public:
	ACubeDebugPawn();

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	void SetFlySpeed(float NewSpeed);
	float GetFlySpeed() const { return FlySpeed; }

protected:
	void MoveForward(float Value);
	void MoveRight(float Value);
	void MoveUp(float Value);
	void Turn(float Value);
	void LookUp(float Value);
	void SpeedUpPressed();
	void SpeedUpReleased();

	UPROPERTY(VisibleAnywhere, Category = "CubeGame")
	TObjectPtr<UCapsuleComponent> CollisionComponent;

	UPROPERTY(VisibleAnywhere, Category = "CubeGame")
	TObjectPtr<UCameraComponent> CameraComponent;

	UPROPERTY(VisibleAnywhere, Category = "CubeGame")
	TObjectPtr<UFloatingPawnMovement> MovementComponent;

	float FlySpeed = 1600.0f;
	float BoostedFlySpeed = 6400.0f;
	bool bBoost = false;
};
