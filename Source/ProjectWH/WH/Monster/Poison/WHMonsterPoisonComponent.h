#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayEffect.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Subsystems/WorldSubsystem.h"
#include "WHMonsterPoisonState.h"
#include "WHMonsterPoisonComponent.generated.h"

class UAbilitySystemComponent;

// 독 피해를 기존 Health 속성에 전달하는 즉시 효과
UCLASS()
class PROJECTWH_API UWHMonsterPoisonDamageEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UWHMonsterPoisonDamageEffect();
};

// 대상마다 중독 효과 하나만 유지하고, 독 종류별 감속을 합쳐 배율 갱신.
// 중독 중이면 감속이 없는 독이어도 붙어 있다(배율 1) — State.Debuff.Poison 태그를 붙여 "중독 상태"를 알린다
UCLASS()
class PROJECTWH_API UWHMonsterPoisonSlowEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UWHMonsterPoisonSlowEffect();
};

// 독 한 종류의 상태와 마지막 적용자의 피해 문맥
struct FWHMonsterPoisonRecord
{
	FWHMonsterPoisonState State;
	FGameplayEffectContextHandle Context;
};

// 독 한 종류의 체력바 아이콘 GE. 중첩이나 만료 시각이 바뀌면 다시 붙인다
struct FWHMonsterPoisonIcon
{
	FActiveGameplayEffectHandle Handle;
	int32 Stacks = 0;
	double ExpiresAt = 0.0;
};

// 대상 하나에 걸린 독을 PoisonId별로 분리해서 관리
struct FWHMonsterPoisonTarget
{
	TWeakObjectPtr<AActor> Avatar;
	TMap<FName, FWHMonsterPoisonRecord> Types;
	TMap<FName, FWHMonsterPoisonIcon> Icons;
	FActiveGameplayEffectHandle SlowHandle;
	float AppliedSlow = 0.f;
	float AppliedAttackSlow = 0.f;
};

// 서버에서 독 수명/피해/감속 관리. 플레이어에 별도 컴포넌트를 붙이지 않음
UCLASS()
class PROJECTWH_API UWHMonsterPoisonSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;
	// 몬스터가 플레이어에게 적용. 아군 버프는 별도 CloudBuff 컴포넌트에서 처리
	bool ApplyPoison(AActor* Monster, AActor* Target, const FWHMonsterPoisonSettings& Settings, int32 AddedStacks = 1);

	// ID를 지정하면 해당 독 중첩만 조회. None이면 모든 종류의 중첩 합계
	UFUNCTION(BlueprintPure, Category="Monster|Poison")
	int32 GetPoisonStacks(AActor* Target, FName PoisonId = NAME_None) const;

private:
	TMap<TWeakObjectPtr<UAbilitySystemComponent>, FWHMonsterPoisonTarget> Poisons;
	void UpdateSlow(UAbilitySystemComponent* ASC, FWHMonsterPoisonTarget& Target);
	void RemoveSlow(UAbilitySystemComponent* ASC, FWHMonsterPoisonTarget& Target);
	void SyncIcons(UAbilitySystemComponent* ASC, FWHMonsterPoisonTarget& Target);
	void AdvanceTarget(UAbilitySystemComponent* ASC, FWHMonsterPoisonTarget& Target, double Now);
	void DealDamage(UAbilitySystemComponent* ASC, const FGameplayEffectContextHandle& Context, float Damage);
};

// 새 독 추가 방법
// 1. 이 클래스를 부모로 BP 컴포넌트를 만들거나 C++ 자식 클래스 추가
// 2. 클래스 기본값의 Monster|Poison에서 PoisonId, 지속 시간, 피해량, 감속 설정
// 3. 해당 컴포넌트를 몬스터 또는 투사체에 추가. 별도 등록 목록은 없음
// 4. 투사체 정지 시 자동 적용하거나, 근접/범위 판정에서 ApplyPoisonToTarget 호출
// 예: 좀비 독은 PoisonId=ZombiePoison으로 분리하면 고블린 독과 각각 유지
// 같은 ID의 설정을 다르게 넣어도 이미 걸린 독은 최초 설정 유지. 다른 효과면 ID도 분리
// 현재 공통 기능은 지속 피해/이속·공속 감소/최대 중첩 폭발. 다른 종류의 효과는 별도 구현 필요
UCLASS(Blueprintable, ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHMonsterPoisonComponentBase : public UActorComponent
{
	GENERATED_BODY()
public:
	UWHMonsterPoisonComponentBase();

	// 독 종류의 수치. 항목별 단위와 예시는 WHMonsterPoisonSettings.h 참고
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Poison")
	FWHMonsterPoisonSettings Poison;

	// 한 번 적중할 때 추가할 중첩 수. 강화형도 같은 독이면 PoisonId는 유지
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Poison", meta=(ClampMin="1"))
	int32 StacksPerApplication = 1;

	// ProjectileMovement의 정지 이벤트에서 자동 적용
	// 근접/범위/오버랩으로 직접 적용할 때는 false로 두고 중복 호출 방지
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Poison")
	bool bApplyOnProjectileStop = true;

	// 서버에서 호출. SourceMonster는 시전자, Target은 맞은 플레이어
	// 시전자를 생략하면 소유 몬스터 또는 투사체 Instigator 사용. 스폰 시 Instigator 지정 필요
	UFUNCTION(BlueprintCallable, Category="Monster|Poison")
	bool ApplyPoisonToTarget(AActor* Target, AActor* SourceMonster);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void HandleProjectileStop(const FHitResult& ImpactResult);
	UPROPERTY(Transient)
	TObjectPtr<UProjectileMovementComponent> Movement;
	UPROPERTY(Transient)
	UProjectileMovementComponent::FOnProjectileStopDelegate OriginalStopHandlers;
	bool bImpactHandled = false;
};

// 고블린 독 기본형. 5초간 최초 현재 체력의 20%, 10중첩 폭발, 감속 20%
// C++ 기본 수치는 MakeSettings에서 지정. BP 기본값에 덮어쓴 수치는 별도 확인
UCLASS(Blueprintable, ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHGoblinShamanPoisonComponent : public UWHMonsterPoisonComponentBase
{
	GENERATED_BODY()
public:
	UWHGoblinShamanPoisonComponent();
	static FWHMonsterPoisonSettings MakeSettings();
};

// 같은 고블린 독을 한 번에 3중첩 적용하는 컴포넌트형 강화형
// 현재 낙하 스킬은 ApplyImpact에서 MakeSettings와 추가 중첩 3을 직접 전달
UCLASS(Blueprintable, ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHGoblinShamanEmpoweredPoisonComponent : public UWHGoblinShamanPoisonComponent
{
	GENERATED_BODY()
public:
	UWHGoblinShamanEmpoweredPoisonComponent();
};

// 기존 에셋에 저장된 클래스 이름 유지용. 새 에셋에는 샤먼 자식 컴포넌트 사용
UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent, DisplayName="Goblin Shaman Poison (Legacy)"))
class PROJECTWH_API UWHMonsterPoisonComponent : public UWHGoblinShamanPoisonComponent
{
	GENERATED_BODY()
};
