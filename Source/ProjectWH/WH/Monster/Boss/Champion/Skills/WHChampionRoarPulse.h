#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHChampionRoarPulse.generated.h"
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
// 대포효 한 번의 압력파. 서버와 클라이언트가 같은 시작 시간으로 확장한다.
// 피해는 없고, 파동이 닿은 플레이어만 한 번 밀어낸다. 거리 밖에서는 아무 효과 없음.
UCLASS()
class PROJECTWH_API AWHChampionRoarPulse : public AActor
{
    GENERATED_BODY()
public:
    AWHChampionRoarPulse();
    void Initialize(float Limit, float Distance, float Duration, float Travel);
    static float PushGoal(float Current, float Limit, float Step);
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void BeginPlay() override;
private:
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Pressure;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Dust;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> PressureMID;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> DustMID;
    UPROPERTY(Replicated) double StartedAt = 0.;
    UPROPERTY(Replicated) float Radius = 650.f;
    UPROPERTY(Replicated) float TravelTime = .65f;
    float PushDistance = 120.f;
    float PushDuration = .22f;
    float PreviousRadius = 0.f;
    TSet<TWeakObjectPtr<AActor>> Processed;
};
