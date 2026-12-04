#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "WHChampionChargeAbility.generated.h"

class AWHMonsterCharacterBase;
class UAnimMontage;
class UAnimSequence;
class UAbilityTask_PlayMontageAndWait;
class UAbilityTask_ApplyRootMotionConstantForce;
class UCurveFloat;
class UWHMonsterWeaponHitbox;
class UGameplayEffect;
class UWHChampionCarryComponent;
class AWHChampionStompWarning;

// 일반 포효 → 돌진 준비 → 돌진 → 회복을 하나의 접근 기술로 실행
// 챔피언 보스 컴포넌트의 Approach Ability Class에 지정해서 사용
// 2페이즈 대포효와는 별개. 여기서는 무적이나 맵 기믹을 실행하지 않음
UCLASS()
class PROJECTWH_API UWHChampionChargeAbility : public UGameplayAbility
{
    GENERATED_BODY()
public:
    UWHChampionChargeAbility();
    // 넘어짐·딜타임·기상 중에는 일반 행동 제한시간으로 강제 종료하지 않음
    bool IsResolvingWallFall() const;
    virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
    virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
    // 기존 몽타주를 그대로 사용. 원본 애니메이션의 자세나 키는 변경하지 않음
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge|Animation")
    TSoftObjectPtr<UAnimMontage> RoarMontage;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge|Animation")
    TSoftObjectPtr<UAnimMontage> StartMontage;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge|Animation")
    TSoftObjectPtr<UAnimMontage> LoopMontage;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge|Animation")
    TSoftObjectPtr<UAnimMontage> RecoverMontage;

    // 출발 속도. 가속이 붙기 전 초당 이동 거리
    // 순간이동을 쓰지 않고 캐릭터 이동 컴포넌트의 바닥·충돌 처리를 사용
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge", meta=(ClampMin="1", Units="cm/s"))
    float ChargeSpeed = 1000.f;
    // 준비 동작을 제외한 실제 돌진 시간
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge", meta=(ClampMin="0.1", Units="s"))
    float ChargeDuration = 2.f;
    // 출발 속도에서 최고 속도에 도달하는 시간. 0이면 처음부터 최고 속도
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge", meta=(ClampMin="0", Units="s"))
    float ChargeAccelerationTime = 1.f;
    // 출발 속도에 곱하는 최고 속도 배율. 기본은 1000 → 2000cm/s
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge", meta=(ClampMin="1"))
    float ChargeMaxSpeedMultiplier = 2.f;
    // 최고 속도에 도달했을 때의 초당 회전 각도. 기존 설정값은 후반 조향에 사용
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge", meta=(ClampMin="0", Units="deg/s"))
    float ChargeTurnSpeed = 10.f;
    // 출발 직후의 추적 속도. 가속이 진행되면 Charge Turn Speed까지 부드럽게 감소
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge", meta=(ClampMin="0", Units="deg/s"))
    float ChargeInitialTurnSpeed = 45.f;
    // 현재 속도로 이 시간 안에 닿을 거리면 방향 확정. 한 번 확정하면 이번 돌진에서는 다시 추적하지 않음
    // 0이면 거리 기준 고정만 끔. 대상을 지나쳤거나 붙잡았을 때는 계속 방향을 유지
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge", meta=(ClampMin="0", Units="s"))
    float ChargeDirectionLockTime = .35f;
    // 모션 재생 속도만 조절. 실제 이동 속도는 위의 Charge Speed에서 조절
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge", meta=(ClampMin="0.1"))
    float ChargePlayRate = 1.f;
    // 포효·준비 중 대상을 따라보는 속도. 실제 돌진 중에는 Charge Turn Speed 사용
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge", meta=(ClampMin="0"))
    float PreparationTurnSpeed = 90.f;

    // 정상 돌진 종료 후 속도를 줄이는 시간. 기본 회복 모션은 0.42초에 발의 미끄러짐이 끝남
    // 0이면 즉시 정지. 변경할 때는 회복 모션의 발 디딤 시점도 함께 맞춰야 함
    // 장애물에 막히거나 능력이 취소된 경우에는 이 감속 이동을 하지 않음
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge|Recovery", meta=(ClampMin="0", ClampMax="0.8", Units="s"))
    float RecoveryBrakeDuration = .42f;

    // 근접 공격과 같은 피해 효과를 사용. 실제 피해량은 공격력과 기존 피해 계산을 따름
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge|Hitbox")
    TSoftClassPtr<UGameplayEffect> ChargeDamageEffect;
    // 앞으로 내민 왼팔의 본 또는 소켓. 팔이 움직이면 타격 상자도 함께 움직임
    // 본이 없으면 몸통으로 대신 판정하지 않고 돌진을 취소
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge|Hitbox")
    FName ChargeHitboxBone = TEXT("Elbow_L");
    // 위 본의 로컬 좌표 기준 위치. 캐릭터 전방 축과 본의 축은 다를 수 있음
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge|Hitbox")
    FVector ChargeHitboxOffset = FVector::ZeroVector;
    // 본 기준 상자의 회전. 팔꿈치나 전완 모양에 맞출 때 사용
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge|Hitbox")
    FRotator ChargeHitboxRotation = FRotator::ZeroRotator;
    // 전체 크기가 아닌 절반 크기. 기본은 팔꿈치 주변 50cm 크기의 상자
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge|Hitbox", meta=(ClampMin="1"))
    FVector ChargeHitboxExtent = FVector(25.f, 25.f, 25.f);
    // 서버 플레이 테스트에서 돌진 판정을 녹색 상자로 표시
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Charge|Hitbox")
    bool bDrawChargeHitbox = false;

private:
    bool bJumpFollowup = false;
    bool bHoldingJumpPreparation = false;
    double JumpLaunchNotBefore = 0.;
    double JumpTargetFreeSince = -1.;
    bool CanLaunchJumpFollowup();
    enum class EStage : uint8 { Roar, Prepare, Charge, Recover, Stomp, Fall, Down, GetUp };
    bool PlaySequence(UAnimSequence* Sequence, bool bHoldLastPose = false);
    void StartStomp();
    void PrepareStompWarning(float Delay, const FVector& RecoveryOffset);
    float StompHitDelay = 1.1f;
    // 해제 후 0.18초만 제동 자세를 거치고, 총 0.9초에 내려찍도록 시각을 고정
    double StompTransitionAt = 0.;
    double StompImpactAt = 0.;
    float StompPreparationRate = 1.2f;
    void ApplyStompDamage();
    // 경고를 시작할 때 바닥 중심과 반경을 확정. 표시와 피해가 서로 다른 위치를 쓰지 않게 공유
    FVector StompCenter = FVector::ZeroVector;
    float StompRadius = 180.f;
    UPROPERTY(Transient) TObjectPtr<AWHChampionStompWarning> StompWarning;
    double EndStageStartedAt = 0.;
    double FallDuration = 0.;
    bool bStompHitProcessed = false;
    FDelegateHandle ChargeStaggerFilter;
    void RemoveChargeStaggerFilter();
    EStage Stage = EStage::Roar;
    bool PlayStage(UAnimMontage* Montage, float Rate = 1.f);
    void StopStageTask();
    void StartCharge();
    void UpdateCharge();
    // 이동 틱 안에서 받은 충돌은 저장만 하고 다음 갱신에서 모션을 전환
    // 충돌 콜백 도중 루트 이동을 제거하면 같은 이동 틱의 처리가 꼬일 수 있음
    UFUNCTION() void OnChargeCapsuleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor,
        UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);
    bool IsChargeWall(const FHitResult& Hit) const;
    FHitResult PendingWallHit;
    bool bPendingWallHit = false;
    FVector ChargeProgressLocation = FVector::ZeroVector;
    double ChargeProgressAt = 0.;
    UFUNCTION() void OnStageFinished();
    UFUNCTION() void FinishChargeMovement();
    void BeginRecovery(bool bBlocked, const FHitResult* WallHit = nullptr);
    void ApplyWallImpactDamage(const FHitResult& WallHit);
    UFUNCTION() void CancelCharge();
    UPROPERTY(Transient) TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;
    UPROPERTY(Transient) TObjectPtr<UAbilityTask_ApplyRootMotionConstantForce> MovementTask;
    UPROPERTY(Transient) TObjectPtr<UAnimMontage> ActiveMontage;
    // 제동 속도 곡선. 런타임에 생성하며 원본 애니메이션에는 이동 키를 추가하지 않음
    UPROPERTY(Transient) TObjectPtr<UCurveFloat> BrakeStrengthCurve;
    TWeakObjectPtr<AWHMonsterCharacterBase> Monster;
    TWeakObjectPtr<AActor> Target;
    FTimerHandle UpdateTimer;
    double LastUpdateAt = 0.;
    double ChargeStartedAt = 0.;
    double StageDeadline = 0.;
    uint16 ChargeRootMotionId = 0;
    void StopChargeRootMotion();
    // 가까워지거나 지나친 뒤 뒤늦게 꺾어 쫓아가지 않도록 이번 돌진의 방향 고정 여부 기억
    bool bChargeDirectionLocked = false;
    bool bRotationSaved = false;
    bool bSavedControllerYaw = false;
    bool bSavedDesiredRotation = false;
    bool bSavedOrientMovement = false;
    bool bRootMotionModeSaved = false;
    uint8 SavedRootMotionMode = 0;
    void RestoreRootMotionMode();
    UFUNCTION() void ApplyChargeHit(const FHitResult& Hit);
    void CloseChargeHitbox();
    UFUNCTION() void OnCarriedPlayerBlocked(const FHitResult& Hit);
    void ReleaseCarriedPlayer();
    UPROPERTY(Transient) TObjectPtr<UWHChampionCarryComponent> CarryComponent;
    // 공용 타격 상자를 돌진 중에만 생성. 포효·준비·회복 중에는 피해가 없음
    UPROPERTY(Transient) TObjectPtr<UWHMonsterWeaponHitbox> ChargeHitbox;
    // 돌진 루프가 반복돼도 같은 대상에게는 한 돌진당 한 번만 처리
    TSet<TWeakObjectPtr<AActor>> ChargeHitActors;
    // 이번 돌진에서 무적이 아닌 플레이어를 실제로 맞혔는지 기억
    // 붙잡기가 풀리거나 대상이 사망해도 적중 기록은 돌진 종료까지 유지
    bool bChargeHitPlayer = false;
};
