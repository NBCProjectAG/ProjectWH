#pragma once

#include "GameFramework/Actor.h"
#include "WHReaperCrescentFan.generated.h"

class UStaticMeshComponent;

// Three ground-following blades. Each lane stops at its first impact.
UCLASS(Blueprintable)
class AWHReaperCrescentFan : public AActor
{
    GENERATED_BODY()

public:
    AWHReaperCrescentFan();
    float Damage = 0.f;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    virtual void Tick(float DeltaSeconds) override;

protected:
    virtual void BeginPlay() override;

    UPROPERTY(EditDefaultsOnly, Category="검기", meta=(DisplayName="좌우 벌림각", ClampMin="0", ClampMax="85", Units="Degrees"))
    float SpreadAngle = 26.f;

    UPROPERTY(EditDefaultsOnly, Category="검기", meta=(DisplayName="전진 속도", ClampMin="1", Units="cm/s"))
    float Speed = 1250.f;

    UPROPERTY(EditDefaultsOnly, Category="검기", meta=(DisplayName="이동 거리", ClampMin="1", Units="cm"))
    float TravelDistance = 2200.f;

private:
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Blades;
    TArray<FVector> Directions;
    UPROPERTY(Replicated) uint8 SpentLanes = 0;
    UPROPERTY(Replicated) double LaunchTime = 0.;
    TSet<TWeakObjectPtr<AActor>> HitTargets;
    void SweepLane(int32 Index, const FVector& From, const FVector& To);
    TWeakObjectPtr<class AWHReaperFurrow> Furrows[3];
    float Distance = 0.f;
    void PositionBlades();
};
