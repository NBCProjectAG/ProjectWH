#pragma once

#include "WH/PCG/Environment/Breakables/WHBreakableProp.h"
#include "WHLichLifeVessel.generated.h"

UCLASS(Blueprintable)
class PROJECTWH_API AWHLichLifeVessel : public AWHBreakableProp
{
    GENERATED_BODY()
public:
    AWHLichLifeVessel();
    virtual void Tick(float DeltaTime) override;
protected:
    virtual void BeginPlay() override;
private:
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> LifeCurrent;
    TArray<FVector> Points;
    bool bCurrentReleased = false;
    float ReleaseElapsed = 0.f;
    UPROPERTY() TObjectPtr<class UGeometryCollection> GlassFragments;
    UFUNCTION() void OnGlassBroken(AWHBreakableProp* Prop);
    UFUNCTION(NetMulticast, Reliable) void ShowGlassFracture();
public:

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="라이프 베슬")
    TObjectPtr<UStaticMeshComponent> Crystal;
};
