#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WH/Monster/Poison/WHMonsterPoisonSettings.h"
#include "WHSuicideZombieDeathComponent.generated.h"
class UDecalComponent;
class UMaterialInterface;
class UGameplayEffect;

USTRUCT()
struct FWHZombieExplosionWarning
{
    GENERATED_BODY()
    UPROPERTY() double ImpactTime = -1.;
    UPROPERTY() FVector Center = FVector::ZeroVector;
    UPROPERTY() float Radius = 0.f;
    UPROPERTY() bool bDeathWarning = false;
};
class UNiagaraSystem;
class UNiagaraComponent;

// 살아 있을 때는 일반 몬스터처럼 싸우고, 죽어서 쓰러진 뒤에만 폭발한다.
// 사망·AI 종료·루팅은 기존 몬스터 처리를 그대로 사용한다.
UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHSuicideZombieDeathComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHSuicideZombieDeathComponent();
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
    // 사망이 확정된 서버에서 한 번만 폭발한다. 일반 사망은 타이머, 뛰어들기는 착지에서 호출한다.
    void OnDiveImpact();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    // 사망 직후 바로 터지지 않고 몸이 쓰러질 시간을 준다. 서버에서 한 번만 계산한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zombie|Death Explosion", meta=(ClampMin="0.1", Units="s"))
    float ExplosionDelay = 0.9f;
    // 시체 몸통을 중심으로 한 구형 피해 반경. 벽 뒤와 회피 무적 대상은 제외한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zombie|Death Explosion", meta=(ClampMin="1.0", Units="cm"))
    float ExplosionRadius = 250.f;
    // 기존 전투 계산에 전달할 공격력 배율. 고정 피해량이 아니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zombie|Death Explosion", meta=(ClampMin="0.0"))
    float DamageMultiplier = 2.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zombie|Death Explosion")
    TSubclassOf<UGameplayEffect> DamageEffect;
    // 폭발에 맞은 플레이어에게 부패 독 적용. 벽 뒤·회피 무적은 폭발과 동일하게 제외한다.
    // 부패 독은 폭발 피해와 별개라 DamageMultiplier를 0으로 둬도 독만 적용할 수 있다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zombie|Decay Poison")
    bool bApplyDecayPoison = true;
    // 기본 5초, 매초 현재 체력의 5% 피해, 이속 15%·공속 30% 감소. 주효과는 공속 감소다.
    // PoisonId가 같은 독은 재적중 시 시간만 갱신한다. 샤먼 독과는 별도로 유지된다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zombie|Decay Poison")
    FWHMonsterPoisonSettings DecayPoison;
    // 이 메시의 몸통 본. 래그돌로 이동한 실제 시체 위치에서 터뜨린다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zombie|Death Explosion")
    FName ExplosionBone = TEXT("Spine1");
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zombie|VFX")
    TObjectPtr<UNiagaraSystem> CloudEffect;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zombie|VFX")
    TObjectPtr<UNiagaraSystem> SplashEffect;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zombie|VFX", meta=(ClampMin="0.1"))
    float EffectScale = 1.f;
    // 구름 생성 후 방출을 멈출 시간. 남은 입자는 자기 수명에 따라 사라진다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zombie|VFX", meta=(ClampMin="0.1", Units="s"))
    float CloudDuration = 2.f;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, ReplicatedUsing=OnRep_Exploded, Category="Zombie|Death Explosion")
    bool bExploded = false;
private:
    void Explode();
    FVector GetBlastCenter() const;
    void UpdateWarning(float Remaining, const FVector& Center);
    void DrawWarning(float Progress);
    UFUNCTION() void OnRep_Warning();
    UPROPERTY(ReplicatedUsing=OnRep_Warning) FWHZombieExplosionWarning Warning;
    UPROPERTY() TObjectPtr<UMaterialInterface> WarningMaterial;
    UPROPERTY(Transient) TObjectPtr<UDecalComponent> WarningCircle;
    UFUNCTION() void OnDiveLanded(const FHitResult& Hit);
    bool bDeathObserved = false;
    bool bVisualPlayed = false;
    double DeathTime = 0.0;
    UPROPERTY(Replicated) FVector ExplosionLocation = FVector::ZeroVector;
    UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> ActiveCloud;
    FTimerHandle CloudStopTimer;

    UFUNCTION() void OnRep_Exploded();
    void StopCloud();
};
