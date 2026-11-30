#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHChampionStompWarning.generated.h"
class UDecalComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

// 발구르기 전 바닥에만 표시하는 경고 원. 피해 판정은 돌진 능력이 담당
// 서버가 정한 중심·반경·타격 시각을 모든 클라이언트에 전달하며 발 본을 따라 움직이지 않음
UCLASS()
class PROJECTWH_API AWHChampionStompWarning : public AActor
{
    GENERATED_BODY()
public:
    AWHChampionStompWarning();
    // 지연 생성 중 호출. 표시 반경은 피해 판정에 사용하는 반경과 같은 값
    void InitializeWarning(float InRadius, float Delay);
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void BeginPlay() override;
private:
    UPROPERTY(VisibleAnywhere) TObjectPtr<UDecalComponent> Circle;
    UPROPERTY() TObjectPtr<UMaterialInterface> CircleMaterial;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> DynamicMaterial;
    UPROPERTY(ReplicatedUsing=RefreshWarning) float Radius = 180.f;
    UPROPERTY(Replicated) double ImpactServerTime = 0.;
    UFUNCTION() void RefreshWarning();
};
