#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHRelicStorageWidget.generated.h"

class UBorder;
class UGridInventoryComponent;
class UTextBlock;
class UUniformGridPanel;
class UWidget;
class UWHRelicComponent;
class UWHRelicEntryWidget;

/**
 * I 키로 여닫는 유물 보관함 창 (UI 매니저 Menu 레이어).
 * 위쪽 착용칸 5개 + 아래쪽 보관함 5x4. 레이아웃은 C++로 만들고 칸은 WBP_WHRelicEntry를 재사용한다
 * (끌어서 착용·해제·교체, 더블클릭 착용, 툴팁은 칸 위젯이 처리).
 * 창 밖에 놓으면 칸 위젯의 드래그 취소 처리로 바닥에 유물 오브로 버려진다.
 */
UCLASS()
class PROJECTWH_API UWHRelicStorageWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UWHRelicStorageWidget(const FObjectInitializer& ObjectInitializer);

	/** 이 플레이어의 보관함 창을 연다/닫는다 (로컬 전용) */
	static void Toggle(APlayerController* PC);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual bool NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	/** 칸 위젯 클래스 (보관·착용 공용) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Relic")
	TSoftClassPtr<UWHRelicEntryWidget> RelicEntryWidgetClass;

	/** 칸 하나의 크기 (px) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Relic")
	float SlotSize = 72.f;

private:
	void BuildLayout();
	void CreateSlots();
	void Close();

	UFUNCTION()
	void Refresh();

	/** PlayerState가 늦게 복제되는 클라에서 다시 찾는다 */
	bool ResolveComponents();

	UPROPERTY(Transient)
	TObjectPtr<UBorder> Panel;

	UPROPERTY(Transient)
	TObjectPtr<UWidget> EquipRow;

	UPROPERTY(Transient)
	TObjectPtr<UUniformGridPanel> StorageGrid;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CountText;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UWHRelicEntryWidget>> EquipSlots;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UWHRelicEntryWidget>> StorageSlots;

	UPROPERTY(Transient)
	TObjectPtr<UWHRelicComponent> RelicComponent;

	UPROPERTY(Transient)
	TObjectPtr<UGridInventoryComponent> InventoryComponent;
};
