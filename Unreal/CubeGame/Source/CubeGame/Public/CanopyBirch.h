#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CanopyBirch.generated.h"

class UProceduralMeshComponent;
class UMaterialInterface;

UENUM(BlueprintType)
enum class ECanopyBirchForm : uint8
{
    Mature,
    Young,
    Ancient
};

/** Silver birch study. The origin is at soil level, above the buried roots. */
UCLASS()
class CUBEGAME_API ACanopyBirch : public AActor
{
    GENERATED_BODY()

public:
    ACanopyBirch();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void PostRegisterAllComponents() override;

    UPROPERTY(Transient, DuplicateTransient, VisibleAnywhere, BlueprintReadOnly, Category="Birch")
    TObjectPtr<UProceduralMeshComponent> Mesh;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Birch")
    ECanopyBirchForm Form = ECanopyBirchForm::Mature;

    UPROPERTY(EditAnywhere, Category="Birch")
    int32 Seed = 1463;

    UPROPERTY(EditAnywhere, Category="Birch", meta=(ClampMin="0.5",ClampMax="1.5"))
    float LeafScale = 1.f;

    UPROPERTY(EditAnywhere, Category="Birch")
    TObjectPtr<UMaterialInterface> Surface;

private:
    void Rebuild();
};
