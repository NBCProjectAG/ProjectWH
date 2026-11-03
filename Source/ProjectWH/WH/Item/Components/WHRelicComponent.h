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
class UWHRelicRuntimeComponent;
struct FWHRunPlayerMessageStruct;
struct FWHRunSavePlayerStruct;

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
	
	// INDEX_NONE: 미착용. 0~4: 착용칸.
	UPROPERTY(BlueprintReadOnly, Category = "WH|Relic")
	int32 EquippedSlotIndex = INDEX_NONE;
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
	
	// 착용칸 5칸, 처음부터 전부 열림 (보너스칸 해금은 더 이상 칸 수에 영향 없음).
	static constexpr int32 RelicEquipSlotCount = 5;
	static constexpr int32 MaxRelicEquipSlotCount = RelicEquipSlotCount;

	// 보관함(미착용) 최대 개수 = 보관함 창 5x4칸. 착용한 유물은 세지 않는다.
	static constexpr int32 MaxStoredRelicCount = 20;

	// 현재 실제로 착용 가능한 칸 수.
	UFUNCTION(BlueprintPure, Category = "WH|Relic")
	int32 GetRelicEquipSlotCount() const
	{
		return RelicEquipSlotCount;
	}

	UFUNCTION(BlueprintPure, Category = "WH|Relic")
	int32 GetMaxRelicEquipSlotCount() const
	{
		return MaxRelicEquipSlotCount;
	}

	// 보관함에 더 넣을 수 있는 개수.
	UFUNCTION(BlueprintPure, Category = "WH|Relic")
	int32 GetFreeStorageCount() const;

	UFUNCTION(BlueprintPure, Category = "WH|Relic")
	bool IsBonusRelicSlotUnlocked() const
	{
		return bBonusRelicSlotUnlocked;
	}

	UFUNCTION(BlueprintPure, Category = "WH|Relic")
	bool IsRelicEquipSlotUnlocked(int32 InEquipSlotIndex) const
	{
		return InEquipSlotIndex >= 0
			&& InEquipSlotIndex < GetRelicEquipSlotCount();
	}

	// 보유한 유물이 착용 중인지 확인합니다.
	UFUNCTION(BlueprintPure, Category = "WH|Relic")
	bool IsRelicEquipped(FGuid InstanceId) const;

	// 보관함 UI에서 표시할 미착용 유물 목록입니다.
	UFUNCTION(BlueprintPure, Category = "WH|Relic")
	TArray<FWHRelicEntry> GetStoredRelics() const;

	// 착용 슬롯 한 칸의 내용을 조회합니다.
	UFUNCTION(BlueprintPure, Category = "WH|Relic")
	bool GetRelicInEquipSlot(int32 EquipSlotIndex,	FWHRelicEntry& OutEntry) const;

	// 소유 클라이언트에서 호출하면 서버로 요청됩니다.
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "WH|Relic")
	void ServerEquipRelic(	FGuid InstanceId,	int32 TargetEquipSlotIndex);

	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "WH|Relic")
	void ServerUnequipRelic(FGuid InstanceId);
	
	UFUNCTION(BlueprintPure, Category = "WH|Relic")
	bool IsRelicDefinition(FName DefinitionId) const;

	UFUNCTION(BlueprintPure, Category = "WH|Relic")
	bool FindRelic(	FGuid InstanceId,	FWHRelicEntry& OutEntry) const;

		// 서버에서 유물을 추가.
		// 반환값은 실제로 추가된 개수.
	UFUNCTION(BlueprintCallable,BlueprintAuthorityOnly,	Category = "WH|Relic")
	int32 AddRelic(	FName DefinitionId,	int32 Count = 1);
	
	// 서버: 드롭한 유물의 남은 발동 횟수를 유지해서 다시 추가합니다.
	// 새 인스턴스 ID를 발급하고 미착용 상태로 보관합니다.
	bool AddRelicWithState(const FWHRelicEntry& InEntry);

		// 서버에서 유물 한 개를 제거.
	UFUNCTION(	BlueprintCallable,	BlueprintAuthorityOnly,	Category = "WH|Relic")
	bool RemoveRelic(FGuid InstanceId);

	//* 유물 효과가 실제로 성공한 뒤 호출.
		// 유지형 유물은 그대로 남음.
		// 횟수 제한형 유물은 남은 횟수를 1 감소, 0이 될 시 유물을 제거.
	UFUNCTION(	BlueprintCallable,	BlueprintAuthorityOnly,	Category = "WH|Relic")
	bool RecordSuccessfulActivation(FGuid InstanceId);

	// 서버: 런 중단 저장. 불러오면 보유 유물과 보너스칸을 통째로 바꾸고 효과를 다시 건다.
	void SaveRunState(FWHRunSavePlayerStruct& OutState) const;
	void LoadRunState(const FWHRunSavePlayerStruct& InState);
	
protected:
	virtual void BeginPlay() override;

	virtual void EndPlay(
		const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UWHRelicRuntimeComponent> RuntimeEffects;

	UPROPERTY(ReplicatedUsing = OnRep_Relics)
	TArray<FWHRelicEntry> Relics;
	
	UPROPERTY(ReplicatedUsing = OnRep_BonusRelicSlotUnlocked)
	bool bBonusRelicSlotUnlocked = false;

	UFUNCTION()
	void OnRep_BonusRelicSlotUnlocked();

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
	
	bool IsEntryEquipped(const FWHRelicEntry& Entry) const
	{
		return IsRelicEquipSlotUnlocked(Entry.EquippedSlotIndex);
	}
};
