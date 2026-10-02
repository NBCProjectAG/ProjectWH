


#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "AbilitySystemInterface.h"
#include "GameplayTagContainer.h"
#include "NativeGameplayTags.h"
#include "WHMonsterCharacterBase.generated.h"

namespace WHMonsterTags
{
	/** 몬스터 종류 태그의 부모 (Monster.Species.<이름>). 보스는 Monster.Species.Boss.<이름> */
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Species);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Species_Boss);
}

class UWHAbilitySystemComponent;
class UWHCharacterAttributeSet;
class UWHMonsterMeleeAbility;
class UPhysicalAnimationComponent;

struct FOnAttributeChangeData;
struct FWHLootAllLootedMessageStruct;

UCLASS()
class PROJECTWH_API AWHMonsterCharacterBase
	: public ACharacter
	, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AWHMonsterCharacterBase();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	
	// 서버에서 몬스터 소음 발생
	void ReportMonsterNoise(FName NoiseTag);
	
	// 사망 상태 조회
	UFUNCTION(BlueprintPure, Category = "Monster|State")
	bool IsDead() const { return bIsDead; }

	/** 몬스터 종류 (도감/처치 수/사망 원인). DT_WHMonsters 행과 같은 태그 */
	UFUNCTION(BlueprintPure, Category = "Monster|Species")
	FGameplayTag GetSpeciesTag() const { return SpeciesTag; }

	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	
	// 실행 중 선택한 몬스터에 테스트 충격
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Monster|HitReaction")
	void TestPhysicalHit();
	
	// 이 몬스터의 근접 공격 클래스
	TSubclassOf<UWHMonsterMeleeAbility> GetMeleeAbilityClass() const
	{
		return MeleeAbilityClass;
	}
	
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

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monster|GAS")
	TObjectPtr<UWHAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monster|GAS")
	TObjectPtr<UWHCharacterAttributeSet> AttributeSet;
	
	// 서버에서 초기 스탯 적용
	void InitializeMonsterStats();

	// 몬스터 종류. 몬스터마다 Monster.Species.<이름> 태그 하나 (RECORDS.md §6.2)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Species", meta = (Categories = "Monster.Species"))
	FGameplayTag SpeciesTag;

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
	
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 체력 변화 감지
	void HandleHealthChanged(const FOnAttributeChangeData& Data);

	// 서버에서 사망 처리
	virtual void HandleDeath();

	// 클라이언트에 사망 상태 도착
	UFUNCTION()
	void OnRep_IsDead();

	// 블루프린트에서 사망 연출 구현
	UFUNCTION(BlueprintImplementableEvent, Category = "Monster|State")
	void OnDeath();

	UPROPERTY(ReplicatedUsing = OnRep_IsDead, BlueprintReadOnly, Category = "Monster|State")
	bool bIsDead = false;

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
	FTimerHandle HitReactionTimerHandle;
	
	// 지정한 부위에 충격 적용
    void PlayPhysicalHitReaction(
        FName HitBoneName,
        const FVector& HitDirection);
	
	// 몬스터별 근접 공격 능력
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|Combat")
	TSubclassOf<UWHMonsterMeleeAbility> MeleeAbilityClass;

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

};
