//WHRelicWindowWidget.h

// WHRelicWindowWidget.h

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHRelicWindowWidget.generated.h"

class UGridInventoryComponent;
class UUniformGridPanel;
class UWHRelicComponent;
class UWHRelicEntryWidget;
class UDragDropOperation;

UENUM(BlueprintType)
enum class EWHRelicPanelType : uint8
{
	Storage UMETA(DisplayName = "유물 보관함"),
	Equipment UMETA(DisplayName = "유물 착용칸")
};

UCLASS(Abstract, Blueprintable)
class PROJECTWH_API UWHRelicWindowWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	virtual void NativeTick(
		const FGeometry& MyGeometry,
		float InDeltaTime) override;

	virtual bool NativeOnDrop(
		const FGeometry& InGeometry,
		const FDragDropEvent& InDragDropEvent,
		UDragDropOperation* InOperation) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Relic")
	EWHRelicPanelType PanelType = EWHRelicPanelType::Storage;

	// 보관함의 슬롯은 이 Grid에 생성합니다.
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UUniformGridPanel> RelicGrid;

	// 착용칸은 WBP에서 직접 배치합니다.
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWHRelicEntryWidget> RelicEquipSlot0;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWHRelicEntryWidget> RelicEquipSlot1;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWHRelicEntryWidget> RelicEquipSlot2;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWHRelicEntryWidget> RelicEquipSlot3;

	// false이면 잠긴 보너스 칸만 숨깁니다.
	// 해금되면 설정과 관계없이 표시합니다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Relic")
	bool bShowLockedBonusSlot = false;

	// 보관함에서 생성할 슬롯 위젯 클래스입니다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Relic")
	TSubclassOf<UWHRelicEntryWidget> RelicEntryWidgetClass;

	UPROPERTY(
		EditDefaultsOnly,
		BlueprintReadOnly,
		Category = "WH|Relic",
		meta = (ClampMin = "1"))
	int32 ColumnCount = 4;

private:
	UPROPERTY(Transient)
	TObjectPtr<UWHRelicComponent> RelicComponent;

	UPROPERTY(Transient)
	TObjectPtr<UGridInventoryComponent> InventoryComponent;

	UFUNCTION(BlueprintCallable, Category = "WH|Relic")
	void RefreshRelics();

	void RefreshDesignerPreview();

	void RefreshEquipmentSlots(bool bDesignerPreview);
};