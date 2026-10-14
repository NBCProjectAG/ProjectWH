#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayEffectTypes.h"
#include "WH/Item/Types/WHRelicTypes.h"
#include "WHRelicRuntimeComponent.generated.h"

class UAbilitySystemComponent;
class UGameplayEffect;
class UWHRelicComponent;
class UAnimMontage;
class AWHItemEffectVisualActor;

struct FWHRuntimeAuraHandles
{
	TArray<FActiveGameplayEffectHandle> Effects;
};

struct FWHRuntimeRelicState
{
	FGuid InstanceId;
	FName DefinitionId;
	FWHRelicRuntimeSettings Settings;
	int32 KillStacks = 0;
	double KillExpiresAt = 0.;
	TArray<FActiveGameplayEffectHandle> OwnedHandles;
	FActiveGameplayEffectHandle AttackHandle, DefenseHandle, MultiplierHandle, MoveHandle, ProjectileHandle;
	TMap<TWeakObjectPtr<UAbilitySystemComponent>, FWHRuntimeAuraHandles> AuraTargets;
};

struct FWHRuntimeDamageEvent
{
	TWeakObjectPtr<AActor> Target;
	float Damage = 0.f;
	bool bKilled = false;
	float ConsumableLifeStealPercent = 0.f;
};

// PlayerState의 기존 유물 컴포넌트가 생성합니다. 전투/AI/캐릭터 담당 파일은 수정하지 않습니다.
UCLASS()
class PROJECTWH_API UWHRelicRuntimeComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UWHRelicRuntimeComponent();
	void Synchronize(UWHRelicComponent* RelicOwner);
	void ResetRuntime();
	void RefreshConsumableLifeSteal();
	void TrackZombieEffect(UAbilitySystemComponent* SourceASC, FActiveGameplayEffectHandle Handle);
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	friend class FWHRelicRuntimeGameplayTest;
	friend class FWHConsumableLifeStealRuntimeTest;
	friend class FWHItemVisualLifecycleTest;
	friend class FWHItemVisualCandidatesTest;
	friend class FWHItemVisualDisabledTest;
	TSet<FActiveGameplayEffectHandle> ZombieEffectHandles;
	UPROPERTY(Transient)
	TObjectPtr<AWHItemEffectVisualActor> ItemVisuals;
	bool HasActiveZombieEffect() const;
	void UpdateItemVisuals();
	TWeakObjectPtr<UWHRelicComponent> ParentRelics;
	TWeakObjectPtr<UAbilitySystemComponent> OwnerASC;
	TArray<FWHRuntimeRelicState> States;
	TMap<TWeakObjectPtr<UAbilitySystemComponent>, FDelegateHandle> HealthListeners;
	TArray<TWeakObjectPtr<AActor>> PendingMonsters;
	TArray<FWHRuntimeDamageEvent> PendingDamage;
	FDelegateHandle SpawnHandle, MoveSpeedHandle, ProjectileChangedHandle;
	TWeakObjectPtr<UAnimMontage> LastDashMontage;
	TSet<TWeakObjectPtr<AActor>> DashHits;
	FVector PreviousLocation = FVector::ZeroVector;
	bool bWasDashContactPhase = false;
	bool bUpdatingModifiers = false;
	bool bNeedsMoveBridge = false;
	bool bAttackAbilitiesBlocked = false;
	bool bPendingSynchronize = false;
	double LastPsychoHitAt = -1000.;
	double LastSealActivatedAt = -1000.;
	void UpdateAttackBlock(bool bDashOnly);
	double NextAuraUpdate = 0.;
	void BindPawn();
	void BindMonster(AActor* Actor);
	void OnActorSpawned(AActor* Actor);
	void OnMonsterHealthChanged(const FOnAttributeChangeData& Data, TWeakObjectPtr<AActor> Target);
	void ProcessDamageEvents();
	float GetConsumableLifeStealPercent() const;
	void UpdateDamageMonitoring();
	void UpdateOwnedModifiers();
	void UpdateAuras();
	void UpdateDashContacts();
	void UpdateMoveSpeed();
	void RemoveState(FWHRuntimeRelicState& State);
	FActiveGameplayEffectHandle ApplyEffect(UAbilitySystemComponent* Target, TSubclassOf<UGameplayEffect> EffectClass,
		float Magnitude, FGameplayTag AssetTag = FGameplayTag());
	void SetModifier(FActiveGameplayEffectHandle& Handle, TSubclassOf<UGameplayEffect> EffectClass, float Magnitude);
	void OnMoveSpeedChanged(const FOnAttributeChangeData& Data);
	void OnProjectileCountChanged(const FOnAttributeChangeData& Data);
};
