//WHItemInstanceStatsComponent.h

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WH/Item/Types/WHItemStatTypes.h"
#include "WHItemInstanceStatsComponent.generated.h"

class UGridInventoryComponent;
struct FWHRunSavePlayerStruct;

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
	
	// 서버: 새 장비의 옵션을 생성합니다.
	// 인벤토리에 추가하지는 않습니다.
	// 재획득할 때는 호출하지 않습니다.
	bool TryGenerateEquipmentRolls(
		FName DefinitionId,
		FRandomStream& RandomStream,
		TArray<FWHItemStatRollStruct>& OutRolls) const;

	// 서버: 이미 확정된 옵션을 가진 장비 한 개를 추가합니다.
	// 성공하면 새 인벤토리 InstanceId를 반환합니다.
	// 여기서는 랜덤 값을 생성하지 않습니다.
	bool TryAddEquipmentWithRolls(
		FName DefinitionId,
		const TArray<FWHItemStatRollStruct>& InRolls,
		FGuid& OutInstanceId);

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
	
	// DT 기본값과 인스턴스 추가값을 조회하여 표시 데이터를 만듭니다.
	// 값을 생성하거나 변경하지 않습니다.
	UFUNCTION(BlueprintPure, Category = "WH|Item Stats")
	TArray<FWHItemStatDisplayStruct> GetStatDisplay(FGuid InstanceId) const;

	// 서버: 런 중단 저장. 불러오기는 인벤토리를 먼저 되살린 뒤에 (같은 InstanceId에 다시 붙는다).
	void SaveRunState(FWHRunSavePlayerStruct& OutState) const;
	void LoadRunState(const FWHRunSavePlayerStruct& InState);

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