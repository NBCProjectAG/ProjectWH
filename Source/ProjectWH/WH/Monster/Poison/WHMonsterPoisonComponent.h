#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayEffect.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Subsystems/WorldSubsystem.h"
#include "WHMonsterPoisonState.h"
#include "WHMonsterPoisonComponent.generated.h"

class UAbilitySystemComponent;

UCLASS()
class PROJECTWH_API UWHMonsterPoisonDamageEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UWHMonsterPoisonDamageEffect();
};

/** A single aggregate slow per target; the subsystem updates its magnitude. */
UCLASS()
class PROJECTWH_API UWHMonsterPoisonSlowEffect : public UGameplayEffect
{
	GENERATED_BODY()
public:
	UWHMonsterPoisonSlowEffect();
};

struct FWHMonsterPoisonRecord
{
	FWHMonsterPoisonState State;
	FGameplayEffectContextHandle Context;
};

struct FWHMonsterPoisonTarget
{
	TWeakObjectPtr<AActor> Avatar;
	TMap<FName, FWHMonsterPoisonRecord> Types;
	FActiveGameplayEffectHandle SlowHandle;
	float AppliedSlow = 0.f;
};

/** Server-owned monster mechanic; does not install components on players. */
UCLASS()
class PROJECTWH_API UWHMonsterPoisonSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;
	bool ApplyPoison(AActor* Monster, AActor* Target, const FWHMonsterPoisonSettings& Settings, int32 AddedStacks = 1);

	/** No ID returns the sum of stacks; specify an ID to inspect one poison kind. */
	UFUNCTION(BlueprintPure, Category="Monster|Poison")
	int32 GetPoisonStacks(AActor* Target, FName PoisonId = NAME_None) const;

private:
	TMap<TWeakObjectPtr<UAbilitySystemComponent>, FWHMonsterPoisonTarget> Poisons;
	void UpdateSlow(UAbilitySystemComponent* ASC, FWHMonsterPoisonTarget& Target);
	void RemoveSlow(UAbilitySystemComponent* ASC, FWHMonsterPoisonTarget& Target);
	void AdvanceTarget(UAbilitySystemComponent* ASC, FWHMonsterPoisonTarget& Target, double Now);
	void DealDamage(UAbilitySystemComponent* ASC, const FGameplayEffectContextHandle& Context, float Damage);
};

/** Generic parent: derive a Blueprint or native component and configure its Poison. */
UCLASS(Blueprintable, ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHMonsterPoisonComponentBase : public UActorComponent
{
	GENERATED_BODY()
public:
	UWHMonsterPoisonComponentBase();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Poison")
	FWHMonsterPoisonSettings Poison;

	/** Application strength belongs to the skill; the poison kind stays the same. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Poison", meta=(ClampMin="1"))
	int32 StacksPerApplication = 1;

	/** Disable for melee/area poison and invoke ApplyPoisonToTarget explicitly. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster|Poison")
	bool bApplyOnProjectileStop = true;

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

/** Five-second snapshot DOT, ten-stack burst, and 20% slow. */
UCLASS(Blueprintable, ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHGoblinShamanPoisonComponent : public UWHMonsterPoisonComponentBase
{
	GENERATED_BODY()
public:
	UWHGoblinShamanPoisonComponent();
	static FWHMonsterPoisonSettings MakeSettings();
};

/** Skill two shares the shaman poison kind, but adds three stacks per target. */
UCLASS(Blueprintable, ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHGoblinShamanEmpoweredPoisonComponent : public UWHGoblinShamanPoisonComponent
{
	GENERATED_BODY()
public:
	UWHGoblinShamanEmpoweredPoisonComponent();
};

/** Existing assets keep this serialized class; new assets use the named shaman child. */
UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent, DisplayName="Goblin Shaman Poison (Legacy)"))
class PROJECTWH_API UWHMonsterPoisonComponent : public UWHGoblinShamanPoisonComponent
{
	GENERATED_BODY()
};
