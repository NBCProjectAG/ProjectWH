#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "WH/Monster/Ability/WHMonsterMeleeAbility.h"
#include "WHBansheeBlackOrb.generated.h"

class AAIController;
class UDecalComponent;
class UMaterialBillboardComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UMaterialInterface;
class UGameplayEffect;
class ACharacter;

USTRUCT(BlueprintType)
struct FWHBansheeOrbSettings
{
    GENERATED_BODY()
    // 구체 아래 지면 기준 수평 반경. 300cm = 반지름 3m.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1", Units="cm")) float PullRadius = 300.f;
    // 입력을 막지 않고 더하는 안쪽 이동 속도. 플레이어 달리기보다 낮게 두면 걸어서 탈출 가능.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", Units="cm/s")) float PullSpeed = 180.f;
    // 생성 후 압축하면서 당기는 시간. 끝나는 순간 한 번만 폭발한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.1", Units="s")) float CompressionDuration = 1.5f;
    // 폭발도 공중 구체가 아닌 바로 아래 지면 중심의 수평 반경으로 판정한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1", Units="cm")) float ExplosionRadius = 300.f;
    // 다른 층에 있는 플레이어에게 흡입과 피해가 전달되지 않도록 발밑 높이 차이를 제한한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", Units="cm")) float MaxGroundHeightDifference = 120.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", Units="cm")) float OrbHeight = 200.f;
    // 처음 지름 1m에서 30cm까지 압축. 폭발 시에는 피해 범위까지 빠르게 확장한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1", Units="cm")) float InitialDiameter = 100.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1", Units="cm")) float CompressedDiameter = 30.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float DamageMultiplier = 1.f;
};

// 밴시 BP에서 캐스팅·거리·흡입 세기를 조절하는 설정. 다른 몬스터에는 붙이지 않는다.
UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHBansheeBlackOrbComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Black Orb") FWHBansheeOrbSettings Orb;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Black Orb") TObjectPtr<UAnimMontage> CastMontage;
    // 몽타주 원본 시간 기준 구체가 나타나는 시점. 손을 모으는 동작에 맞춰 조절한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Black Orb", meta=(ClampMin="0", Units="s")) float ReleaseTime = .9f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Black Orb", meta=(ClampMin="0.1")) float CastPlayRate = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Black Orb", meta=(ClampMin="0.1", Units="s")) float Cooldown = 5.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Black Orb", meta=(ClampMin="1", Units="cm")) float CastRange = 1200.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Black Orb") TSubclassOf<UGameplayEffect> DamageEffect;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Black Orb|Visual") TObjectPtr<UMaterialInterface> OrbMaterial;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Black Orb|Visual") TObjectPtr<UMaterialInterface> WaveMaterial;
    // 몬스터마다 따로 기록. BP 기본값이나 다른 밴시의 쿨타임을 바꾸지 않는다.
    double NextCastTime = 0.;
    // 밴시만 사용하는 거리 유지. 비명을 쓸 수 있으면 먼저 밀고, 아니면 안전한 뒤쪽으로 물러난다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Combat Spacing") bool bMaintainCombatDistance = true;
    // 이 거리 안에서는 후퇴한다. 공격 사거리나 쿨타임을 바꾸는 값은 아니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Combat Spacing", meta=(ClampMin="100", Units="cm")) float RetreatStartDistance = 400.f;
    // 후퇴를 시작하면 여기까지 벌린다. 시작 거리와 차이를 둬 앞뒤로 떨지 않게 한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Combat Spacing", meta=(ClampMin="150", Units="cm")) float PreferredCombatDistance = 550.f;
    // 마법이 쿨타임이어도 이 거리 안에서는 더 다가가지 않고 기다린다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Combat Spacing", meta=(ClampMin="200", Units="cm")) float HoldCombatDistance = 700.f;
    bool UpdateCombatSpacing(AAIController* AI, AActor* Target);
private:
    bool bRetreating = false;
    double NextSpacingPathTime = 0.;
};

// 서버에서 흡입·피해를 판정하고, 클라이언트는 같은 시작 시각으로 압축·폭발을 표시한다.
UCLASS()
class PROJECTWH_API AWHBansheeBlackOrb : public AActor
{
    GENERATED_BODY()
public:
    AWHBansheeBlackOrb();
    // 서버와 소유 클라이언트가 동일한 범위·회피 조건으로 이번 이동의 흡입량을 계산한다.
    FVector CalculatePullOffset(ACharacter* Player, float DeltaSeconds) const;
    // 밴시 전용 복제본에만 실행하는 에셋 준비. 폭발 크기가 컴포넌트 배율을 따르게 한다.
    UFUNCTION(BlueprintCallable, Category="Banshee|Black Orb|Editor")
    static bool PrepareExplosionAsset(UNiagaraSystem* System);
    UPROPERTY(Replicated) FWHBansheeOrbSettings Settings;
    UPROPERTY(Replicated) double StartedAt = 0.;
    UPROPERTY(Replicated) TObjectPtr<UMaterialInterface> OrbMaterial;
    UPROPERTY(Replicated) TObjectPtr<UMaterialInterface> WaveMaterial;
    UPROPERTY() TSubclassOf<UGameplayEffect> DamageEffect;
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    // 구체 바로 아래에 실제 폭발 반경을 표시한다. 폭발·취소 시 함께 사라진다.
    UPROPERTY() TObjectPtr<UDecalComponent> GroundWarning;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Core;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Wave;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Wisps;
    TSet<TWeakObjectPtr<ACharacter>> PullSources;
    // 압축 구체와 따로 재생하는 검은 연기 폭발. 화염과 발광은 없는 전용 에셋이다.
    UPROPERTY() TObjectPtr<UNiagaraComponent> BurstSmoke;
    // 폭발을 섬광, 중심 발광, 굵은 연기, 가느다란 분출로 나눠 표시한다.
    UPROPERTY() TArray<TObjectPtr<UMaterialBillboardComponent>> BurstLayers;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> BurstLayerMaterials;
    UPROPERTY() TObjectPtr<UMaterialInterface> BillowMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> FlashMaterial;
    void UpdateBurstLayers(float Age);
    bool bBurstVisualStarted = false;
    bool bExploded = false;
    double NextPullUpdate = 0.;
    friend class FWHBansheeOrbTest;
    void ClearPulls();
    bool CanAffect(ACharacter* Player, float Radius) const;
    void UpdatePull();
    void Explode();
};

// 기존 BT의 공격 요청 창구를 재사용하지만 손 공격·무기 히트박스는 사용하지 않는 마법 능력.
UCLASS()
class PROJECTWH_API UWHBansheeBlackOrbAbility : public UWHMonsterMeleeAbility
{
    GENERATED_BODY()
public:
    virtual bool CanStartMeleeAttack(const AWHMonsterCharacterBase* Monster, const AActor* Target) const override;
    virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
    virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
private:
    TWeakObjectPtr<AActor> Target;
    TWeakObjectPtr<AWHBansheeBlackOrb> SpawnedOrb;
    FTimerHandle ReleaseTimer;
    UFUNCTION() void ReleaseOrb();
    UFUNCTION() void CastFinished();
    UFUNCTION() void CastCancelled();
};

