#pragma once

#include "WH/PCG/Environment/Breakables/WHBreakableProp.h"
#include "WHLichLifeVessel.generated.h"

UCLASS(Blueprintable)
class PROJECTWH_API AWHLichLifeVessel : public AWHBreakableProp
{
    GENERATED_BODY()
public:
    AWHLichLifeVessel();
    void UseFinalRitualColors();
    void BeginPedestalSink();
    void BeginEmergence();
    bool IsPedestalSinking() const { return SinkStartTime >= 0.; }
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void Tick(float DeltaTime) override;
protected:
    virtual void BeginPlay() override;
private:
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> LifeCurrent;
    UPROPERTY(ReplicatedUsing=OnRep_SinkStartTime) double SinkStartTime = -1.;
    UFUNCTION() void OnRep_SinkStartTime();
    UPROPERTY(ReplicatedUsing=ApplyRitualColors) bool bFinalRitualColors = false;
    UFUNCTION() void ApplyRitualColors();
    UPROPERTY() TObjectPtr<UMaterialInterface> CrimsonCurrent;
    UPROPERTY() TObjectPtr<UMaterialInterface> CrimsonShard;
    FVector PedestalStart;
    FVector PedestalRest, CrystalRest;
    UPROPERTY(Replicated) double EmergenceTime = -1.;
    double SinkDistance = 0.;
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
