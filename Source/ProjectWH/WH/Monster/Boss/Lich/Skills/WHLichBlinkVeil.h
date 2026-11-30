#pragma once
#include "GameFramework/Actor.h"
#include "WHLichBlinkVeil.generated.h"

UCLASS(Transient)
class PROJECTWH_API AWHLichBlinkVeil : public AActor
{
    GENERATED_BODY()
public:
    AWHLichBlinkVeil();
    void Start(bool bArriving);
    virtual void Tick(float DeltaSeconds) override;
private:
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Veil;
    UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> Ink;
    bool bArrival=false;
    float Age=0.f;
};
