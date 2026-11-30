#pragma once
#include "Components/ActorComponent.h"
#include "WHLichPhaseOneWalk.generated.h"

UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHLichPhaseOneWalk : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHLichPhaseOneWalk();
    /** World-space velocity in cm/s. Send zero to stop. */
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Lich|Movement")
    void RequestWalkVelocity(FVector Velocity);
    float GetCarryWeight() const;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
protected:
    virtual void BeginPlay() override;
    virtual void TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Tick) override;
private:
    UPROPERTY(Replicated) bool bCarry = false;
    UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> Body;
    FVector DesiredVelocity = FVector::ZeroVector;
    float CarryProgress = 0.f;
    bool bPreparing = false;
};
