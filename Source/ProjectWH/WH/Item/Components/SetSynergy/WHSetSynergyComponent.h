//WHSetSynergyComponent.h

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayEffectTypes.h"
#include "TimerManager.h"
#include "WH/Item/Types/WHSetSynergyTypes.h"
#include "WHSetSynergyComponent.generated.h"

class APawn;
class APlayerState;
class UAbilitySystemComponent;
class UGridInventoryComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWHSetSynergyChangedDelegate);

// 인벤토리와 같은 BP_WHPlayerState에 추가합니다.
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHSetSynergyComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHSetSynergyComponent();

	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		Category = "WH|Set Synergy",
		meta = (RowType = "WHSetSynergyRowStruct"))
	TObjectPtr<UDataTable> SetSynergyTable;

	// 체크하지 않으면 세트 효과를 사용하지 않습니다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		ReplicatedUsing = OnRep_SetSynergyState,
		Category = "WH|Set Synergy")
	bool bEnableSetSynergy = false;

	// 체크하지 않으면 UI에서 점수와 미활성 항목을 숨깁니다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly,
		ReplicatedUsing = OnRep_SetSynergyState,
		Category = "WH|Set Synergy")
	bool bShowSetSynergyPoints = false;

	UPROPERTY(BlueprintAssignable, Category = "WH|Set Synergy")
	FWHSetSynergyChangedDelegate OnSetSynergiesChanged;

	UFUNCTION(BlueprintPure, Category = "WH|Set Synergy")
	TArray<FWHSetSynergyStateStruct> GetSetSynergyStates() const
	{
		return SetSynergyStates;
	}

	// 장비창 표시용.
	// 비공개: 활성 효과 이름과 설명만 표시.
	// 공개: 점수와 활성 여부도 표시.
	UFUNCTION(BlueprintPure, Category = "WH|Set Synergy")
	FText GetSetSynergyDisplayText() const;

	// 나중에 아이템 툴팁에서 점수를 공개할 때 사용합니다.
	// 비공개 설정이면 빈 텍스트를 반환합니다.
	UFUNCTION(BlueprintPure, Category = "WH|Set Synergy")
	FText GetItemSetSynergyText(FName ItemId) const;

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly,
		Category = "WH|Set Synergy")
	void SetSynergyEnabled(bool bInEnabled);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly,
		Category = "WH|Set Synergy")
	void SetSynergyPointsVisible(bool bInVisible);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly,
		Category = "WH|Set Synergy")
	void RefreshSetSynergies();

protected:
	virtual void BeginPlay() override;

	virtual void EndPlay(
		const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class FWHEquipmentTwoStatRuntimeTest;
	UPROPERTY(Transient)
	TObjectPtr<UGridInventoryComponent> Inventory;

	UPROPERTY(ReplicatedUsing = OnRep_SetSynergyState)
	TArray<FWHSetSynergyStateStruct> SetSynergyStates;

	TWeakObjectPtr<UAbilitySystemComponent> AppliedAbilitySystem;

	// 이 컴포넌트가 적용한 세트 GE만 저장합니다.
	TMap<FName, FActiveGameplayEffectHandle> ActiveEffects;

	FTimerHandle RetryTimer;

	bool bRefreshing = false;
	bool bEndingPlay = false;

	UFUNCTION()
	void OnRep_SetSynergyState();

	UFUNCTION()
	void HandlePawnSet(APlayerState* InPlayerState,	APawn* InNewPawn, APawn* InOldPawn);

	void BindInventory();
	void ScheduleRefresh();

	bool ApplySynergyEffect(FName SynergyId, const FWHSetSynergyRowStruct& Rule, UAbilitySystemComponent* ASC);

	void RemoveSynergyEffect(FName SynergyId);
	void RemoveAllSynergyEffects();
};
