#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHRelicStorageWidget.generated.h"

class UBorder;
class UGridInventoryComponent;
class UInputAction;
class USoundBase;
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
 * 떠 있는 동안 캐릭터 조작은 막는다. 제목줄을 끌면 창이 옮겨지고 그 자리는 로컬 설정에 남는다.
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
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	/** 여닫기 입력 (창이 떠 있으면 게임 입력이 막혀서 창이 직접 받아 닫는다) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Relic")
	TSoftObjectPtr<UInputAction> ToggleAction;

	/** 칸 위젯 클래스 (보관·착용 공용) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Relic")
	TSoftClassPtr<UWHRelicEntryWidget> RelicEntryWidgetClass;

	/** 칸 하나의 크기 (px) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Relic")
	float SlotSize = 72.f;

private:
	void BuildLayout();
	void CreateSlots();
	UFUNCTION()
	void Close();

	UFUNCTION()
	void Refresh();

	/** 창 위치를 화면 안으로 맞춰 적용한다 */
	void SetPanelOffset(FVector2D Offset);

	/** 끌어 옮긴 창 위치 (화면 오른쪽 가운데 기준). 로컬 설정에 저장 */
	FVector2D PanelOffset = FVector2D(-48.f, 0.f);

	bool bDraggingPanel = false;
	FVector2D DragGrabOffset = FVector2D::ZeroVector;

	/** PlayerState가 늦게 복제되는 클라에서 다시 찾는다 */
	bool ResolveComponents();

	UPROPERTY(Transient)
	TObjectPtr<UBorder> Panel;

	UPROPERTY(Transient)
	TObjectPtr<UWidget> Header;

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

	/** 열 때 소리 (설정 RelicStorageOpenSound를 올려 쥔다) */
	UPROPERTY(Transient)
	TObjectPtr<USoundBase> OpenSound;
};
