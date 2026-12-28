#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CanopyOak.generated.h"

class UProceduralMeshComponent;

UENUM(BlueprintType)
enum class ECanopyOakForm : uint8
{
    Mature,
    Young,
    Ancient
};

/** Hand-composed oaks. All positions are relative to the root collar. */
UCLASS()
class CUBEGAME_API ACanopyOak : public AActor
{
    GENERATED_BODY()
public:
    ACanopyOak();
    virtual void OnConstruction(const FTransform& Transform) override;

    virtual void PostRegisterAllComponents() override;

    UPROPERTY(Transient, DuplicateTransient, VisibleAnywhere, BlueprintReadOnly, Category="Oak")
    TObjectPtr<UProceduralMeshComponent> Mesh;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Oak")
    ECanopyOakForm Form = ECanopyOakForm::Mature;

    UPROPERTY(EditAnywhere, Category="Oak")
    bool bTrailingVines = false;

    UPROPERTY(EditAnywhere, Category="Oak", meta=(ClampMin="0.5",ClampMax="1.5"))
    float LeafScale = 1.08f;

    UPROPERTY(EditAnywhere, Category="Oak")
    int32 Seed = 817;

    UPROPERTY(EditAnywhere, Category="Oak")
    TObjectPtr<UMaterialInterface> Surface;

private:
    void Rebuild();

};
