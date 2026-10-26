#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHChampionLandingShockwave.generated.h"
class UDecalComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
// 착지한 뒤에만 생성하는 충격파. 미리 범위를 알리는 경고 원이 아니며 피해도 주지 않음
// 서버가 전파 시간을 기준으로 경직을 판정하고 클라이언트는 같은 시간으로 원형 파동을 표시
UCLASS()
class PROJECTWH_API AWHChampionLandingShockwave : public AActor
{
    GENERATED_BODY()
public:
    AWHChampionLandingShockwave();
    void InitializeWave(float InRadius,float InTravelTime,float InStaggerTime);
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void BeginPlay() override;
private:
    UPROPERTY(VisibleAnywhere) TObjectPtr<UDecalComponent> Ring;
    UPROPERTY() TObjectPtr<UMaterialInterface> WaveMaterial;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Material;
    UPROPERTY(Replicated) float Radius=900.f;
    UPROPERTY(Replicated) float TravelTime=.35f;
    UPROPERTY(Replicated) double StartedAt=0.;
    float StaggerTime=.65f;
    float PreviousRadius=0.f;
    // 회피 무적으로 통과한 상대도 처리 완료로 기록해 뒤늦게 다시 경직시키지 않음
    TSet<TWeakObjectPtr<AActor>> Processed;
};
