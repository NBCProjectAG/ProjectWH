//WHItemInstanceStatsComponent.h

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WH/Item/Types/WHItemStatTypes.h"
#include "WHItemInstanceStatsComponent.generated.h"

class UGridInventoryComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWHItemStatsChangedDelegate);

/**
 * 인벤토리 장비의 인스턴스별 추가값을 보관합니다.
 * GridInventoryComponent와 같은 액터에 추가합니다.
 * 실제 수치 등록은 서버에서만 허용합니다.
 */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHItemInstanceStatsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHItemInstanceStatsComponent();

	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// 옵션 또는 조회에 필요한 인벤토리 데이터가 갱신되면 알립니다.
	// 구독자는 TryGetItemStats로 준비 여부를 확인해야 합니다.
	UPROPERTY(BlueprintAssignable, Category = "WH|Item Stats")
	FWHItemStatsChangedDelegate OnItemStatsChanged;

	// 서버에서 이미 검증·확정한 옵션을 새 인스턴스에 연결합니다.
	// 같은 InstanceId에 중복 등록하거나 기존 값을 덮어쓰지 않습니다.
	bool RegisterItemStats(
		FGuid InstanceId,
		const TArray<FWHItemStatRollStruct>& InRolls);

	// 인벤토리 아이템과 옵션 기록이 모두 준비되었을 때 true.
	UFUNCTION(BlueprintPure, Category = "WH|Item Stats")
	bool TryGetItemStats(
		FGuid InstanceId,
		FWHItemInstanceStatsStruct& OutStats) const;

	// 정상적인 추가값 0은 true + 0.
	// 기록 또는 해당 태그가 없으면 false.
	UFUNCTION(BlueprintPure, Category = "WH|Item Stats")
	bool TryGetStatBonus(
		FGuid InstanceId,
		FGameplayTag StatTag,
		int32& OutBonus) const;

protected:
	virtual void BeginPlay() override;

	virtual void EndPlay(
		const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UGridInventoryComponent> Inventory;

	UPROPERTY(ReplicatedUsing = OnRep_Entries)
	TArray<FWHItemInstanceStatsStruct> Entries;

	const FWHItemInstanceStatsStruct* FindEntry(
		FGuid InstanceId) const;

	void NotifyServerStatsChanged();

	UFUNCTION()
	void HandleInventoryChanged();

	UFUNCTION()
	void OnRep_Entries();
};