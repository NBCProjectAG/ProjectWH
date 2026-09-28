#pragma once
#include "Commandlets/Commandlet.h"
#include "GridInventoryBuildUICommandlet.generated.h"

/** Generates editable templates; adds missing ItemIcon widgets while preserving existing layouts. */
UCLASS()
class UGridInventoryBuildUICommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    UGridInventoryBuildUICommandlet();
    virtual int32 Main(const FString& Params) override;
};
