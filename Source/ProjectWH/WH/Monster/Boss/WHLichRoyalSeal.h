#pragma once
#include "CoreMinimal.h"
#include "WHLichCombatAI.h"
#include "WHLichRoyalSeal.generated.h"

USTRUCT()
struct FWHRoyalSealCast
{
    GENERATED_BODY()
    UPROPERTY() FVector_NetQuantize10 Ground = FVector::ZeroVector;
    UPROPERTY() double Start = -1.;
};

UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent, DisplayName="왕의 인장"))
class PROJECTWH_API UWHLichRoyalSeal : public UWHLichPlannedSkill
{
    GENERATED_BODY()
public:
    UWHLichRoyalSeal();
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장", meta=(DisplayName="폭발 경계 반경", ToolTip="X·Y·Z에 안쪽·중간·바깥 경계 반경을 cm 단위로 입력하세요. 폭발은 바깥부터 안쪽으로 진행합니다.")) FVector Radii = FVector(1000,3000,5000);
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장", meta=(DisplayName="첫 폭발 예고 시간", Units="s", ClampMin=".2")) float Warning = 2.4f;
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장", meta=(DisplayName="폭발 간격", Units="s", ClampMin=".2")) float Interval = 1.5f;
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장|피해", meta=(DisplayName="기본 적중 피해", ClampMin="0")) float Damage = 24.f;
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장|피해", meta=(DisplayName="바깥 폭발 배율", ClampMin="0")) float OuterDamageMultiplier = 1.f;
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장|피해", meta=(DisplayName="중간 폭발 배율", ClampMin="0")) float MiddleDamageMultiplier = 2.f;
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장|피해", meta=(DisplayName="중앙 폭발 배율", ClampMin="0")) float InnerDamageMultiplier = 3.f;
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장", meta=(DisplayName="재사용 대기 시간", Units="s", ClampMin="1")) float Cooldown = 20.f;
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장", meta=(DisplayName="지팡이 찍기 모션")) TObjectPtr<class UAnimSequence> Strike;
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장", meta=(DisplayName="마법진 재질")) TObjectPtr<UMaterialInterface> Sigil;
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장", meta=(DisplayName="솟구치는 파도 높이", Units="cm", ClampMin="10")) float EruptionHeight = 360.f;
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장", meta=(DisplayName="다음 폭발 전 소강 시간", Units="s", ClampMin="0.02", ToolTip="현재 파도가 완전히 꺼진 뒤 다음 고리가 터질 때까지의 시간입니다. 폭발 간격의 절반 이하로 제한합니다.")) float QuietGap = .20f;
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장|망령", meta=(DisplayName="망자의 숨소리")) TObjectPtr<class USoundBase> Breath;
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장|망령", meta=(DisplayName="균열 폭발음")) TObjectPtr<class USoundBase> Rupture;
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장|망령", meta=(DisplayName="고리별 폭발음", ToolTip="바깥, 중간, 가운데 순서입니다. 비어 있는 고리는 균열 폭발음을 사용합니다."))
    TArray<TObjectPtr<USoundBase>> RingBurstSounds;
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장", meta=(DisplayName="솟구치는 안개 재질")) TObjectPtr<UMaterialInterface> RisingMist;
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장|중앙 폭발", meta=(DisplayName="중앙 분출 이펙트")) TObjectPtr<class UNiagaraSystem> CoreExplosion;
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장|중앙 폭발", meta=(DisplayName="추가 충격파")) TArray<TObjectPtr<UNiagaraSystem>> CoreShockwaves;
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장|중앙 폭발", meta=(DisplayName="망령 연기 재질")) TObjectPtr<UMaterialInterface> CoreSmoke;
    UPROPERTY(EditDefaultsOnly, Category="왕의 인장|중앙 폭발", meta=(DisplayName="충격파 메시")) TObjectPtr<UStaticMesh> CoreRingMesh;
    virtual bool CanPlanFor_Implementation(APawn* Target) const override;
    virtual bool StartSkill_Implementation(APawn* Target) override;
    virtual bool IsSkillRunning_Implementation() const override { return CastState.Start >= 0.; }
    virtual void CancelSkill_Implementation() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    virtual void BeginPlay() override;
    virtual void TickComponent(float Dt, ELevelTick Tick, FActorComponentTickFunction* Fn) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    UPROPERTY(ReplicatedUsing=Refresh) FWHRoyalSealCast CastState;
    UFUNCTION() void Refresh();
    UPROPERTY(Transient) TObjectPtr<class UWHLichOrbCast> Spells;
    UPROPERTY(Transient) TObjectPtr<class UDecalComponent> Mark;
    UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> Ink;
    UPROPERTY(Transient) TObjectPtr<class UWHLichDeadWave> Wave;

    UPROPERTY(Transient) TObjectPtr<class UAudioComponent> Voices;
    UPROPERTY(Transient) TObjectPtr<class UProceduralMeshComponent> Tide;
    UPROPERTY(Transient) TArray<TObjectPtr<class UMaterialBillboardComponent>> CoreClouds;
    UPROPERTY(Transient) TObjectPtr<class UStaticMeshComponent> CoreShock;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ShockInk;
    void UpdateCoreBurst(const FVector& Origin, float Life);
    void ClearCoreBurst();
    void BuildTideBand(int32 Ring);

    int32 VisibleBand = INDEX_NONE;
    int32 HeardWarning = INDEX_NONE;
    int32 HeardBurst = INDEX_NONE;
    void UpdateEruption(float Age);
    void HideEruption();

    bool bFinalStrike = false;
    int32 NextBurst = 0;
    double ReadyAt = 0.;
    double Clock() const;
    void HitBand(int32 Band);
};
