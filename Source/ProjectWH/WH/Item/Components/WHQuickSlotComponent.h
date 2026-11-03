//WHQuickSlotComponent.h

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHQuickSlotComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWHQuickSlotChangedDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWHQuickSlotMenuRequestedDelegate);

class UWHQuickSlotHUDWidget;
class UGridInventoryComponent;
struct FWHRunSavePlayerStruct;

UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHQuickSlotComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHQuickSlotComponent();

	// 등록 가능한 칸 수. 실제 아이템은 인벤토리에 남는다.
	UPROPERTY(EditDefaultsOnly, Category = "WH|QuickSlot",
		meta = (ClampMin = "1", ClampMax = "10"))
	int32 SlotCount = 4;
	
	UPROPERTY(EditDefaultsOnly, Category = "WH|QuickSlot")
	bool bKeepRegisteredWhenEmpty = true;

	// 퀵슬롯 봉인 (인벤토리 봉인과 함께). true면 HUD도 Q·E 입력도 쓰지 않는다
	UPROPERTY(EditDefaultsOnly, Category = "WH|QuickSlot")
	bool bSealed = true;

	// 입력 연결 검증용 초기 등록값. 각 값은 아이템 DT의 Row Name.
	// 등록 UI 연결 후에는 비워두고 플레이 중 등록한다.
	UPROPERTY(EditDefaultsOnly, Category = "WH|QuickSlot")
	TArray<FName> InitialItemIds;
	
	UPROPERTY(EditDefaultsOnly, Category = "WH|QuickSlot|UI")
	TSubclassOf<UWHQuickSlotHUDWidget> QuickSlotHUDClass;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "WH|QuickSlot")
	TArray<FName> RegisteredItemIds;

	UPROPERTY(BlueprintReadOnly, Transient, Category = "WH|QuickSlot")
	int32 SelectedIndex = 0;

	UPROPERTY(BlueprintAssignable, Category = "WH|QuickSlot")
	FWHQuickSlotChangedDelegate OnQuickSlotChanged;

	UPROPERTY(BlueprintAssignable, Category = "WH|QuickSlot")
	FWHQuickSlotMenuRequestedDelegate OnSelectionMenuRequested;

	// 등록 UI가 호출할 함수. None을 전달하면 해당 칸을 비운다.
	bool RegisterItem(int32 Index, FName ItemId);

	// 다음 등록 칸으로 선택을 옮긴다 (빈 칸은 건너뜀, 끝에서 처음으로).
	UFUNCTION()
	void SelectNextItem();

	// 실제 사용 가능한 인벤토리 스택을 찾는다.
	FGuid FindUsableInstance(FName ItemId) const;
	
	int32 GetSlotCount() const;
	FName GetRegisteredItemId(int32 Index) const;
	int32 GetSelectedIndex() const;
	bool SelectSlot(int32 Index);

	// 런 중단 저장 (칸별 아이템 ID). 불러오기는 인벤토리를 되살린 뒤에.
	void SaveRunState(FWHRunSavePlayerStruct& OutState) const;
	void LoadRunState(const FWHRunSavePlayerStruct& InState);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	bool IsLocalOwner() const;

	UFUNCTION()
	void UseSelectedItem();

	UFUNCTION()
	void RequestSelectionMenu();
	
	UPROPERTY(Transient)
	TObjectPtr<UWHQuickSlotHUDWidget> QuickSlotHUD;
	
	UPROPERTY(Transient)
	TObjectPtr<UGridInventoryComponent> InventoryComponent;

	bool HasOwnedQuantity(FName ItemId) const;

	UFUNCTION()
	void HandleInventoryChanged();
};