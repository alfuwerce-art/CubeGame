#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "CubeWalkProbe.generated.h"

// Inspection character only. Uses the same collision as the streamed meadow.
UCLASS(Transient)
class ACubeWalkProbe final : public ACharacter
{
	GENERATED_BODY()
public:
	ACubeWalkProbe();
	static bool Requested();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void Finish(bool bSuccess, const TCHAR* Reason);
	bool bAuto = false;
	bool bPositioned = false;
	bool bLanded = false;
	bool bFinished = false;
	int32 Lap = 0, Goal = 0, Crossings = 0, AirFrames = 0, LostFloor = 0;
	double Started = 0, LastTime = 0, LastProgress = 0, Best = 1.e9;
	double Travel = 0, Lowest = 0, Highest = 0;
	FVector Previous = FVector::ZeroVector;
	TArray<FVector2D> Route;
	TArray<float> Frames;
};
