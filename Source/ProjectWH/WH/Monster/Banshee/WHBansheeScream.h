#pragma once
#include "CoreMinimal.h"
#include "WHBansheeBlackOrb.h"
#include "GameFramework/Actor.h"
#include "WHBansheeScream.generated.h"

class AWHBansheeCursedRain;

// 가까이 붙은 상대를 비명으로 밀어내는 설정. 피해 없이 거리를 벌리는 용도다.
UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHBansheeScreamComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Scream") TObjectPtr<UAnimMontage> Montage;
    // 대상 중심이 이 거리 안에 들어오면 구체보다 비명을 먼저 선택한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Scream", meta=(ClampMin="1", Units="cm")) float TriggerDistance = 250.f;
    // 입에서 앞으로 뻗는 최대 거리. 밀어내는 도착점도 이 거리를 넘기지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Scream", meta=(ClampMin="1", Units="cm")) float Radius = 450.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Scream", meta=(ClampMin="0", Units="cm")) float PushDistance = 180.f;
    // 같은 거리를 짧은 시간에 밀수록 힘이 강해진다. 벽에 닿으면 벽 앞에서 멈춘다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Scream", meta=(ClampMin="0.05", Units="s")) float PushDuration = .25f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Scream", meta=(ClampMin="0.1", Units="s")) float WaveTravelTime = .35f;
    // 원본 몽타주 시간 기준. 재생 속도를 바꿔도 같은 자세에서 파동이 나온다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Scream", meta=(ClampMin="0", Units="s")) float ReleaseTime = .65f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Scream", meta=(ClampMin="0.1")) float PlayRate = 1.f;
    // 시전 시작부터 계산한다. 검은 구체 쿨타임과 별개로 관리한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Scream", meta=(ClampMin="0.1", Units="s")) float Cooldown = 8.f;
    // 전방 음파의 반각. 30이면 좌우 합계 60도이며 뒤쪽 상대는 밀지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Scream", meta=(ClampMin="5", ClampMax="70", Units="deg")) float HalfAngle = 30.f;
    // 잔잔한 공기 떨림 횟수. 밀기 횟수가 아니라 연출에만 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Scream", meta=(ClampMin="1", ClampMax="30")) float VibrationFrequency = 18.f;
    // 비명 본동작은 유지하고 마지막 복귀 구간만 빠르게 재생한다. 쿨타임에는 영향을 주지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Scream|Recovery", meta=(ClampMin="0", Units="s")) float RecoveryTailDuration = .9f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Scream|Recovery", meta=(ClampMin="1", ClampMax="4")) float RecoveryPlayRateMultiplier = 2.5f;
    double NextScreamTime = 0.;
    bool CanScream(const AWHMonsterCharacterBase* Monster, const AActor* Target) const;
};

// 밴시 전용 전방 음파. 보스의 원형 포효와 분리하고 한 시전당 한 번만 민다.
UCLASS()
class PROJECTWH_API AWHBansheeScreamPulse : public AActor
{
    GENERATED_BODY()
public:
    AWHBansheeScreamPulse();
    void Initialize(const UWHBansheeScreamComponent* Settings);
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void BeginPlay() override;
private:
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> SoundRings;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> SoundRingMaterials;
    UPROPERTY(Replicated) double ScreamStartedAt = 0.;
    UPROPERTY(Replicated) FVector WaveDirection = FVector::ForwardVector;
    UPROPERTY(Replicated) float Reach = 450.f;
    UPROPERTY(Replicated) float HalfAngle = 30.f;
    UPROPERTY(Replicated) float Frequency = 18.f;
    UPROPERTY(Replicated) float TravelTime = .35f;
    float PushDistance = 180.f;
    float PushDuration = .25f;
    float PreviousFront = 0.f;
    TSet<TWeakObjectPtr<AActor>> Processed;
};

// BT 공격 요청은 하나로 유지. 근접 비명 → 사용 가능한 저주 비 → 검은 구체 순서로 선택한다.
UCLASS()
class PROJECTWH_API UWHBansheeCombatAbility : public UWHBansheeBlackOrbAbility
{
    GENERATED_BODY()
public:
    virtual bool CanStartMeleeAttack(const AWHMonsterCharacterBase* Monster, const AActor* Target) const override;
    virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
    virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
private:
    FTimerHandle RainTimer;
    TWeakObjectPtr<AActor> RainTarget;
    TWeakObjectPtr<AWHBansheeCursedRain> SpawnedRain;
    UFUNCTION() void ReleaseRain();
    UFUNCTION() void RainFinished();
    UFUNCTION() void RainCancelled();
    FTimerHandle ScreamTimer;
    FTimerHandle ScreamRecoveryTimer;
    UFUNCTION() void BeginScreamRecovery();
    TWeakObjectPtr<AWHBansheeScreamPulse> ActivePulse;
    UFUNCTION() void ReleaseScream();
    UFUNCTION() void ScreamFinished();
    UFUNCTION() void ScreamCancelled();
};
