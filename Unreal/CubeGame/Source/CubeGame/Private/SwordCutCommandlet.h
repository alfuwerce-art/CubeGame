#pragma once

#include "Commandlets/Commandlet.h"
#include "SwordCutCommandlet.generated.h"

UCLASS()
class USwordCutCommandlet final : public UCommandlet
{
    GENERATED_BODY()
public:
    virtual int32 Main(const FString& Params) override;
};
