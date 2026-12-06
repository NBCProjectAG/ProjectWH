


#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "AbilitySystemInterface.h"
#include "GameplayTagContainer.h"
#include "NativeGameplayTags.h"
#include "ActiveGameplayEffectHandle.h"
#include "WHMonsterCharacterBase.generated.h"

class UWHMonsterAudioComponent;
class UBrainComponent;

namespace WHMonsterTags
{
	/** 몬스터 종류 태그의 부모 (Monster.Species.<이름>). 보스는 Monster.Species.Boss.<이름> */
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Species);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Species_Boss);
}

class UWHAbilitySystemComponent;
class UWHCharacterAttributeSet;
class UWHStatusEffectComponent;
class UWHMonsterMeleeAbility;
class UGameplayAbility;
class UAnimSequence;
class UPhysicalAnimationComponent;
class UAnimMontage;
class UGameplayEffect;

struct FOnAttributeChangeData;
struct FWHLootAllLootedMessageStruct;

UCLASS()
class PROJECTWH_API AWHMonsterCharacterBase
	: public ACharacter
	, public IAbilitySystemInterface
{
	GENERATED_BODY()
	friend class FWHMonsterCombatInterruptionTest;
	friend class FWHMonsterGuardTest;

public:
	AWHMonsterCharacterBase();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	
	// 서버에서 몬스터 소음 발생
	void ReportMonsterNoise(FName NoiseTag);
	
	// 사망 상태 조회
	UFUNCTION(BlueprintPure, Category = "Monster|State")
	bool IsDead() const { return bIsDead; }

	/** 서버: 쓰러진 월드 시각. 살아 있으면 -1 */
	double GetDeathTimeSeconds() const { return DeathTimeSeconds; }

	/** 몬스터 종류 (도감/처치 수/사망 원인). DT_WHMonsters 행과 같은 태그 */
	UFUNCTION(BlueprintPure, Category = "Monster|Species")
	FGameplayTag GetSpeciesTag() const { return SpeciesTag; }

	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	
	// 실행 중 선택한 몬스터에 테스트 충격
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Monster|HitReaction")
	void TestPhysicalHit();

	// 서버: 스폰 직후 사망 소음 없이 시체 상태로 전환 (1층 시작 보급 시체 등)
	void BecomeCorpse();
	
	// 이 몬스터의 근접 공격 클래스
	TSubclassOf<UWHMonsterMeleeAbility> GetMeleeAbilityClass() const
	{
		return MeleeAbilityClass;
	}
	
	// 컨트롤러가 제어를 시작할 때 이 몬스터의 감지 설정 조회
	float GetMonsterSightRadius() const { return MonsterSightRadius; }
	float GetMonsterLoseSightRadius() const { return MonsterLoseSightRadius; }
	float GetMonsterSightHalfAngle() const { return MonsterSightHalfAngle; }
	float GetMonsterHearingRange() const { return MonsterHearingRange; }
	float GetMonsterSightMaxAge() const { return MonsterSightMaxAge; }
	float GetMonsterHearingMaxAge() const { return MonsterHearingMaxAge; }

	// AIController가 사용할 거리
	float GetCloseTargetKeepDistance() const
	{
		return CloseTargetKeepDistance;
	}
	
	// AI의 접근 불가 대기 시간
	float GetUnreachableTargetWaitTime() const
	{
		return UnreachableTargetWaitTime;
	}
	
	// 경직 GA가 호출: 각 화면에 경직 상체 반응 시작·종료. ImpulseStrength < 0이면 StaggerImpulseStrength
	void SetStaggerVisual(bool bActive, float Duration, float ImpulseStrength = -1.f);

	// 경직이 확정된 뒤 BP에서 재생한 조준·시전 몽타주도 중단
	void InterruptAttackMontages();

	// 이 태그가 있으면 경직 반응 생략 (넉백·공중 등)
	const FGameplayTagContainer& GetHealthStaggerBlockedTags() const
	{
		return HealthStaggerBlockedTags;
	}
	
	// 현재 방어 상태 조회
	UFUNCTION(BlueprintPure, Category = "Monster|Guard")
	bool IsBlocking() const { return bIsBlocking && !bIsDead; }

	// 서버에서 방어 시작
	bool StartBlocking();

	// 서버에서 방어 해제
	void StopBlocking();
	
	// 상태를 바꾸지 않고 방어 시작 가능 여부만 검사
	bool CanStartBlocking() const;
	
	// 서버에서 방패 피격 연출 처리
	// true면 일반 피격 생략. 피해량은 변경하지 않음
	bool TryPlayBlockHitReaction(AActor* Attacker);

	// 방어 시작 또는 마지막으로 정면 공격을 막은 시점부터 남은 시간
	// 가드 태스크가 처음 정한 유지시간을 전달하며, 연타 중에는 매번 다시 계산
	// 이미 방어가 풀렸으면 0을 반환하여 종료된 방어를 다시 살리지 않음
	float GetRemainingGuardTime(float HoldDuration) const;

// 거리별 조준 알림에서 호출. 몽타주 시작은 기존 블루프린트에서 처리
    void BeginReplicatedDistanceAim(UAnimMontage* Montage, float Start, float End, float PlayRate);
    void ApplyReplicatedDistanceAim(UAnimMontage* Montage);
    void EndReplicatedDistanceAim(UAnimMontage* Montage);

private:
    UFUNCTION(NetMulticast, Reliable)
    void Multicast_BeginDistanceAim(UAnimMontage* Montage, float Start, float End,
        float PlayRate, double ServerStartTime, int32 Serial);

    UFUNCTION(NetMulticast, Reliable)
    void Multicast_EndDistanceAim(UAnimMontage* Montage, int32 Serial, bool bInterrupted);

    TWeakObjectPtr<UAnimMontage> DistanceAimMontage;
    float DistanceAimStart = 0.f;
    float DistanceAimEnd = 0.f;
    float DistanceAimRate = 1.f;
    double DistanceAimServerStartTime = 0.0;
    int32 DistanceAimSerial = 0;
    bool bDistanceAimEnded = false;

protected:
    // 몬스터별 소리와 거리 감쇠는 이 컴포넌트의 Sounds에서 설정한다.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Monster|Audio")
    TObjectPtr<UWHMonsterAudioComponent> MonsterAudio;
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monster|GAS")
	TObjectPtr<UWHAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monster|GAS")
	TObjectPtr<UWHCharacterAttributeSet> AttributeSet;

	/** 체력바 위 버프·디버프 아이콘 목록 (모두에게 복제) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monster|GAS")
	TObjectPtr<UWHStatusEffectComponent> StatusEffectComponent;
	
	// 서버에서 초기 스탯 적용
	void InitializeMonsterStats();

	// 몬스터 종류. 몬스터마다 Monster.Species.<이름> 태그 하나 (RECORDS.md §6.2)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Species", meta = (Categories = "Monster.Species"))
	FGameplayTag SpeciesTag;

	// 몬스터 능력치 표(DT_WHMonsterStats) 줄. 있으면 체력·공격력·받는 피해 감소를 표·층·인원으로 계산하고,
	// 비어 있거나 줄이 없으면 아래 Initial* 값을 그대로 쓴다
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Stats")
	FName StatRowName;

	// 시작 체력은 최대 체력과 동일하게 설정
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Stats",
		meta = (ClampMin = "1.0"))
	float InitialMaxHealth = 100.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Stats",
		meta = (ClampMin = "0.0"))
	float InitialAttackPower = 10.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Stats",
		meta = (ClampMin = "0.0"))
	float InitialDefense = 5.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Stats",
		meta = (ClampMin = "0.0"))
	float InitialMoveSpeed = 300.f;

	// 거리별로 계산한 조준 시간에 곱하는 배율. 0.5면 절반, 2면 두 배
	// 엘리트 자식 BP에서 변경. 발사와 재장전 속도는 기존 값 유지
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Combat|Aim",
		meta = (ClampMin = "0.1", ClampMax = "10.0", UIMin = "0.1", UIMax = "10.0"))
	float AimTimeMultiplier = 1.f;


	// 각 몬스터 BP의 클래스 디폴트에서 설정. 엘리트 자식 BP도 개별 변경 가능
	// 최초로 적을 발견하는 거리. 100은 약 1m
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Perception",
		meta = (ClampMin = "0.0"))
	float MonsterSightRadius = 1500.f;

	// 이미 발견한 적의 시야 유지 거리. 감지 거리보다 작으면 감지 거리로 보정
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Perception",
		meta = (ClampMin = "0.0"))
	float MonsterLoseSightRadius = 1800.f;

	// 정면 기준 한쪽 시야각. 60이면 좌우 합쳐 120도
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Perception",
		meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float MonsterSightHalfAngle = 60.f;

	// 소음을 감지하는 거리. 주변 동료의 지원 요청 범위에도 사용
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Perception",
		meta = (ClampMin = "0.0"))
	float MonsterHearingRange = 1500.f;

	// 시각 감지 정보의 기억 시간. 0이면 만료하지 않음
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Perception",
		meta = (ClampMin = "0.0"))
	float MonsterSightMaxAge = 5.f;

	// 청각 감지 정보의 기억 시간. 행동 트리의 조사 종료 시간과는 별도
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Perception",
		meta = (ClampMin = "0.0"))
	float MonsterHearingMaxAge = 5.f;
	
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 체력 변화 감지
	void HandleHealthChanged(const FOnAttributeChangeData& Data);

	// 서버에서 사망 처리
	virtual void HandleDeath();

	// 서버: 사망 상태 전환 (bReportNoise면 주변 몬스터에 사망 소음)
	void EnterDeadState(bool bReportNoise);

	// 지정한 몬스터는 쓰러지는 모션을 한 번 재생하고 마지막 자세로 남는다.
	UPROPERTY(EditDefaultsOnly, Category = "Monster|Death")
	TObjectPtr<UAnimSequence> DeathPoseAnimation;

	// 클라이언트에 사망 상태 도착
	UFUNCTION()
	void OnRep_IsDead();

	// 블루프린트에서 사망 연출 구현
	UFUNCTION(BlueprintImplementableEvent, Category = "Monster|State")
	void OnDeath();

	UPROPERTY(ReplicatedUsing = OnRep_IsDead, BlueprintReadOnly, Category = "Monster|State")
	bool bIsDead = false;

	double DeathTimeSeconds = -1.0;

	// 체력 변경 구독 해제용ㅇ
	FDelegateHandle HealthChangedDelegateHandle;
	
	// 반복 피해의 소음 발생 간격
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Noise",
		meta = (ClampMin = "0.0"))
	float HurtNoiseInterval = 1.f;

	// 다음 피격 소음을 낼 수 있는 시간
	double NextHurtNoiseTime = 0.0;
	
	// 원래 자세로 돌아오도록 힘을 주는 컴포넌트
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monster|HitReaction")
	TObjectPtr<UPhysicalAnimationComponent> PhysicalAnimationComponent;

	// 물리 피격 초기화
	void InitializePhysicalHitReaction();

	// 물리 반응을 점차 줄임
	void UpdatePhysicalHitReaction();

	// 피격 반응과 타이머 정리
	void StopPhysicalHitReaction();

	// 피격 정보가 없을 때 사용할 상체 본
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|HitReaction")
	FName BodyHitBoneName = TEXT("spine_03");

	// 테스트할 물리 바디의 뼈 이름
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|HitReaction")
	FName TestHitBoneName = TEXT("upperarm_l");

	// 테스트 충격 크기
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|HitReaction",
		meta = (ClampMin = "0.0"))
	float TestHitImpulseStrength = 300.f;

	// 원래 자세로 복귀하는 시간
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|HitReaction",
		meta = (ClampMin = "0.05"))
	float HitReactionDuration = 0.4f;

	// 현재 반응 중인 부위
	FName ActiveHitBoneName = NAME_None;

	// 반응 시작 시간과 갱신 타이머
	double HitReactionStartTime = 0.0;
	
	// 현재 재생 중인 반응의 실제 지속 시간
	float ActiveHitReactionDuration = 0.4f;
	
	FTimerHandle HitReactionTimerHandle;
	
	// 지정한 부위에 충격 적용
    void PlayPhysicalHitReaction(
		FName HitBoneName,
		const FVector& HitDirection,
		float ImpulseStrength = -1.f,
		float ReactionDuration = -1.f);
	
	// 서버에서 각 클라이언트에 피격 연출 전달
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_PlayPhysicalHitReaction(
		FName HitBoneName,
		const FVector& HitDirection);
	
	// 몬스터별 근접 공격 능력
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Combat")
	TSubclassOf<UWHMonsterMeleeAbility> MeleeAbilityClass;

	// 경직 반응 능력 (State.Debuff.Staggered가 붙으면 발동)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Stagger")
	TSubclassOf<UGameplayAbility> StaggerAbilityClass;

	// 서버에서 공격 능력 부여
	void GiveMonsterAbilities();
	
	// 몬스터별 근접 추적 유지 거리
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|AI",
		meta = (ClampMin = "0.0"))
	float CloseTargetKeepDistance = 300.f;
	
	// 루팅 완료 메시지 구독 핸들
	FGameplayMessageListenerHandle AllLootedHandle;

	// 내 시체의 루팅 완료 처리
	void HandleAllLooted(
		FGameplayTag Channel,
		const FWHLootAllLootedMessageStruct& Message);

	// 메시지와 현재 상태 확인의 중복 처리 방지
	bool bCorpseRemovalStarted = false;
    UPROPERTY(ReplicatedUsing=OnRep_CorpseDissolveAt) double CorpseDissolveAt = -1.;
    UFUNCTION() void OnRep_CorpseDissolveAt();
    FTimerHandle CorpseTimer;
    void ScheduleCorpseDissolve(float Delay);
    void StartCorpseDissolve();

	// 디졸브 및 시체 제거까지의 시간
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		Category = "Monster|Corpse",
		meta = (ClampMin = "0.1"))
	float CorpseDissolveDuration = 1.5f;

	// 화면이 있는 머신에서 디졸브 시작
	UFUNCTION(BlueprintImplementableEvent,
		Category = "Monster|Corpse")
	void OnCorpseDissolveStarted(float Duration);
	
	// 접근이 막혔을 때 재탐색하며 기다릴 시간
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		Category = "Monster|AI",
		meta = (ClampMin = "0.1"))
	float UnreachableTargetWaitTime = 5.f;
	
	// 체력 구간에 따른 대경직 사용
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		Category = "Monster|Stagger")
	bool bEnableHealthStagger = true;

	// 일반 고블린은 피해를 받을 때 짧게 경직. 보스 설정 컴포넌트가 있으면 제외
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Stagger")
	bool bEnableDamageStagger = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Stagger",
		meta = (ClampMin = "0.1", Units = "s"))
	float DamageStaggerDuration = 0.25f;

	bool TryDamageStagger(AActor* Attacker);

	UFUNCTION(NetMulticast, Reliable)
	void Multicast_InterruptAttackMontages();

	// 최대 체력 대비 발동 간격
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		Category = "Monster|Stagger",
		meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float HealthStaggerStep = 1.f / 3.f;

	// 행동을 멈추는 시간
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		Category = "Monster|Stagger",
		meta = (ClampMin = "0.1"))
	float StaggerDuration = 0.7f;

	// 대경직의 물리 충격 크기
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		Category = "Monster|Stagger",
		meta = (ClampMin = "0.0"))
	float StaggerImpulseStrength = 900.f;

	// 다음에 검사할 체력 구간 번호
	int32 NextHealthStaggerStep = 1;

	// 넉백·공중 상태 등에서 체력 대경직 차단
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		Category = "Monster|Stagger",
		meta = (Categories = "State"))
	FGameplayTagContainer HealthStaggerBlockedTags;

	// 현재 체력 대경직을 시작할 수 있는지 검사
	virtual bool CanStartHealthStagger() const;
	
	// 지나간 체력 구간을 소모하고 대경직 시도
	bool TryHealthStagger(float NewHealth);

	// 각 화면에서 대경직 연출 중인지 확인
	bool bStaggerVisualActive = false;

	// 대경직·넉백 중에는 소경직 생략
	bool CanPlaySmallHitReaction() const;

	// 각 화면에 대경직 시작·종료 전달
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_SetHealthStaggerVisual(
		bool bActive,
		FName HitBoneName,
		const FVector& HitDirection,
		float ImpulseStrength,
		float ReactionDuration);
	
	// 대경직에서 물리 비중을 유지하는 시간
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		Category = "Monster|Stagger",
		meta = (ClampMin = "0.0"))
	float StaggerHoldTime = 0.25f;

	// 현재 반응에 적용할 유지 시간
	float ActiveHitReactionHoldTime = 0.f;
	
	// 방패를 사용하는 몬스터만 활성화
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		Category = "Monster|Guard")
	bool bCanBlock = false;

	// 서버의 방어 상태를 클라이언트에도 전달
	UPROPERTY(Replicated, BlueprintReadOnly,
		Category = "Monster|Guard")
	bool bIsBlocking = false;
	
	// 방패에 맞았을 때 재생할 몽타주
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		Category = "Monster|Guard")
	TObjectPtr<UAnimMontage> BlockHitMontage;

	// 방패 피격을 인정할 정면 반각
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		Category = "Monster|Guard",
		meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float BlockHitHalfAngle = 60.f;

	// 연속 피격으로 몽타주가 너무 자주 재시작되는 것 방지
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		Category = "Monster|Guard",
		meta = (ClampMin = "0.0"))
	float BlockHitMinInterval = 0.15f;

	// 다음 방패 피격 연출 가능 시간
	// 서버에서만 사용하는 방어 유지시간 기준. 방패 피격 연출 간격과는 별도로 관리
	double LastGuardRefreshTime = 0.0;
	double NextBlockHitTime = 0.0;

	// 방어하는 동안 붙이는 효과 (받는 피해 감소 등). 비우면 연출만
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		Category = "Monster|Guard")
	TSubclassOf<UGameplayEffect> GuardEffectClass;

	// 서버에서 붙인 방어 효과
	FActiveGameplayEffectHandle GuardEffectHandle;

	// 각 화면에 방패 피격 연출 전달
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_PlayBlockHitReaction();

};
