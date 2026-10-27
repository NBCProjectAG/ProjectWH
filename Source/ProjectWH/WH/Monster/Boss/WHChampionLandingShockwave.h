#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayEffectTypes.h"
#include "WHChampionLandingShockwave.generated.h"
class AWHChampionArena;
class UDecalComponent;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
// 착지한 뒤 퍼지는 충격파. 기본은 무피해 경직, 3연속 발구르기만 별도 피해 설정 사용
// 서버가 전파 시간을 기준으로 경직을 판정하고 클라이언트는 같은 시간으로 원형 파동을 표시
UCLASS()
class PROJECTWH_API AWHChampionLandingShockwave : public AActor
{
    GENERATED_BODY()
public:
    AWHChampionLandingShockwave();
    void InitializeWave(float InRadius,float InTravelTime,float InStaggerTime);
    // 3연속 발구르기에서만 호출. 기존 점프 충격파는 이 설정을 호출하지 않아 무피해 유지.
    void ConfigureDamage(const FGameplayEffectSpecHandle& Spec,AWHChampionArena* Arena,float Clearance,float Strength);
    static bool CrossesFront(float Distance,float CapsuleRadius,float Previous,float Current);
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void BeginPlay() override;
private:
    // 기존 바닥 원은 숨기고 입체 파도와 먼지로 표시. 판정은 기존 서버 전파 반경을 그대로 사용
    UPROPERTY(VisibleAnywhere) TObjectPtr<UDecalComponent> Ring;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> WaveMesh;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> DustMesh;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> Debris;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> WaveMID;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> DustMID;
    // 파도가 지나가는 위치에서 파편을 튀김. 충돌이나 피해가 없는 시각 효과 전용
    void UpdateWaveVisuals(float Age, float CurrentRadius);
    static constexpr int32 DebrisCount = 48;
    UPROPERTY() TObjectPtr<UMaterialInterface> WaveMaterial;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Material;
    UPROPERTY(Replicated) float Radius=900.f;
    UPROPERTY(Replicated) float TravelTime=.35f;
    UPROPERTY(Replicated) double StartedAt=0.;
    UPROPERTY() FGameplayEffectSpecHandle DamageSpec;
    UPROPERTY() TWeakObjectPtr<AWHChampionArena> DamageArena;
    UPROPERTY(Replicated) float VisualStrength=1.f;
    float JumpClearance=40.f;
    float StaggerTime=.65f;
    float PreviousRadius=0.f;
    // 회피 무적으로 통과한 상대도 처리 완료로 기록해 뒤늦게 다시 경직시키지 않음
    TSet<TWeakObjectPtr<AActor>> Processed;
};
