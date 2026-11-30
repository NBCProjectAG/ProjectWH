#pragma once
#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "WHChampionJumpSlamAbility.generated.h"

class AWHMonsterCharacterBase;
class AWHChampionStompWarning;
class UAnimMontage;

// 2페이즈 공중 내려찍기. 상승 중 추적 → 최고점 고정 → 착지 시 범위 피해 한 번
// 서버가 실제 캡슐과 경고 원을 이동. 취소·사망·벽 충돌 때 경고와 이동 설정을 정리
UCLASS()
class PROJECTWH_API UWHChampionJumpSlamAbility : public UGameplayAbility
{
    GENERATED_BODY()
public:
    UWHChampionJumpSlamAbility();
    virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
    virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
        const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
    // 테스트에서도 같은 궤적을 사용. Takeoff/Apex/Landing은 원본 몽타주 시각
    static FVector FlightPosition(const FVector& Start, const FVector& End, float Time, float Takeoff, float Apex, float Landing, float Height);
    static float FlightDuration(float Distance,float NearDistance,float ReferenceDistance,float FarDistance,
        float NearTime,float ReferenceTime,float FarTime);
private:
    void UpdateJump();
    bool FindLandingGround(const FVector& Wanted, FVector& Ground) const;
    void ApplyLandingDamage();
    void CompleteLanding();
    // 공중에서 막히면 목표점으로 다시 끌지 않고 실제 중력으로 그 자리에서 낙하
    bool bObstructedFall = false;
    double ObstructedAt = 0.;
    float ObstructedPoseTime = 0.f;
    bool bRootMotionSaved = false;
    uint8 SavedRootMotionMode = 0;
    void RestoreMovement(bool bInAir);
    UFUNCTION() void FinishJump();
    UFUNCTION() void CancelJump();
    TWeakObjectPtr<AWHMonsterCharacterBase> Monster;
    TWeakObjectPtr<AActor> Target;
    UPROPERTY(Transient) TObjectPtr<AWHChampionStompWarning> Warning;
    UPROPERTY(Transient) TObjectPtr<UAnimMontage> ActiveMontage;
    // 플레이어에 막혀 공중에 걸리지 않게 이동 중에만 무시. 원래 무시하던 대상은 보존
    TArray<TWeakObjectPtr<AActor>> AddedMovementIgnores;
    FTimerHandle UpdateTimer;
    FVector StartLocation, LandingPoint;
    float TakeoffTime = .5f, ApexTime = 1.f, LandingTime = 1.55f, PlayRate = 1.f, Height = 300.f, Radius = 300.f;
    float AirPlayRate = 1.f;
    double LandedAt = 0.;
    bool bLocked = false, bAirborne = false, bLanded = false, bSettingsSaved = false;
    bool bSavedControllerYaw = false, bSavedDesiredRotation = false, bSavedOrientMovement = false;
    uint8 SavedMovementMode = 0, SavedCustomMode = 0;
};
