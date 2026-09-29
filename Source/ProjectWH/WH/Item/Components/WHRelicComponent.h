// WHRelicComponent.h

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayEffectTypes.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "WHRelicComponent.generated.h"

class APawn;
class APlayerState;
class UAbilitySystemComponent;
class UWHItemRelicEffectFragment;
struct FWHRunPlayerMessageStruct;

	// 유물 한 개의 런타임 상태.
	// RemainingActivations가 -1이면 발동 횟수 제한이 없음.
	// 발동횟수 오류 난다면 아마 범인은 얘.
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHRelicEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Relic")
	FGuid InstanceId;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Relic")
	FName DefinitionId = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Relic")
	int32 RemainingActivations = INDEX_NONE;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWHRelicsChangedDelegate);

// 플레이어가 보유한 유물과 각 유물의 남은 발동 횟수를 관리.
// BP_WHPlayerState에 추가.
UCLASS(
	ClassGroup = (WH),
	meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHRelicComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHRelicComponent();

	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps) const override;

		// 보유 가능한 유물 개수. 유물 UI의 최대 칸 수로도 사용.
	UPROPERTY(
		EditDefaultsOnly,
		BlueprintReadOnly,
		Category = "WH|Relic",
		meta = (ClampMin = "1"))
	int32 MaxRelicSlots = 8;

	UPROPERTY(BlueprintAssignable, Category = "WH|Relic")
	FWHRelicsChangedDelegate OnRelicsChanged;

	UFUNCTION(BlueprintPure, Category = "WH|Relic")
	TArray<FWHRelicEntry> GetRelics() const
	{
		return Relics;
	}

	UFUNCTION(BlueprintPure, Category = "WH|Relic")
	int32 GetRelicCount() const
	{
		return Relics.Num();
	}
	
	UFUNCTION(BlueprintPure, Category = "WH|Relic")
	bool IsRelicDefinition(FName DefinitionId) const;

	UFUNCTION(BlueprintPure, Category = "WH|Relic")
	bool FindRelic(
		FGuid InstanceId,
		FWHRelicEntry& OutEntry) const;

		// 서버에서 유물을 추가.
		// 반환값은 실제로 추가된 개수.
	UFUNCTION(
		BlueprintCallable,
		BlueprintAuthorityOnly,
		Category = "WH|Relic")
	int32 AddRelic(
		FName DefinitionId,
		int32 Count = 1);

		// 서버에서 유물 한 개를 제거.
	UFUNCTION(
		BlueprintCallable,
		BlueprintAuthorityOnly,
		Category = "WH|Relic")
	bool RemoveRelic(FGuid InstanceId);

	//* 유물 효과가 실제로 성공한 뒤 호출.
		// 유지형 유물은 그대로 남음.
		// 횟수 제한형 유물은 남은 횟수를 1 감소, 0이 될 시 유물을 제거.
	UFUNCTION(
		BlueprintCallable,
		BlueprintAuthorityOnly,
		Category = "WH|Relic")
	bool RecordSuccessfulActivation(FGuid InstanceId);
	
protected:
	virtual void BeginPlay() override;

	virtual void EndPlay(
		const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(ReplicatedUsing = OnRep_Relics)
	TArray<FWHRelicEntry> Relics;

	// 유물 인스턴스별 WhileOwnedEffects 적용 핸들.
	TMap<FGuid, TArray<FActiveGameplayEffectHandle>>
		ActiveEffectsByInstance;
	
	UFUNCTION()
	void HandlePawnSet(
		APlayerState* PlayerState,
		APawn* NewPawn,
		APawn* OldPawn);

	void RefreshOwnedEffects();

	UAbilitySystemComponent* GetOwnerAbilitySystem() const;

	void ApplyOwnedEffectsForRelic(
		const FWHRelicEntry& Entry,
		UAbilitySystemComponent* AbilitySystem);

	void RemoveEffectsForInstance(
		const FGuid& InstanceId,
		UAbilitySystemComponent* AbilitySystem = nullptr);

	void RemoveAllOwnedEffects(
		UAbilitySystemComponent* AbilitySystem = nullptr);
	
	UFUNCTION()
	void OnRep_Relics();

	void BroadcastRelicsChanged();

	const class UWHItemRelicEffectFragment* FindRelicFragment(
		FName DefinitionId) const;
	
	void OnCharacterDeathPrevented(
	FGameplayTag Channel,
	const FWHRunPlayerMessageStruct& Message);

	FGameplayMessageListenerHandle DeathPreventedListenerHandle;
};