// WHQuickSlotHUDWidget.h

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"
#include "WHQuickSlotHUDWidget.generated.h"

class APawn;
class UAbilitySystemComponent;
class UImage;
class UTextBlock;
class UVerticalBox;
class UWHQuickSlotComponent;
class UGridInventoryComponent;
class UWidgetAnimation;

UCLASS(Abstract, Blueprintable)
class PROJECTWH_API UWHQuickSlotHUDWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> MainItemIcon;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> MainQuantityText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UVerticalBox> SelectionList;

	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// 목록이 열려 있는 동안 화면 아무 곳이나 누르면 닫는다 (목록 칸은 버튼이 먼저 받음)
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UWHQuickSlotComponent> QuickSlots;
	
	UPROPERTY(Transient)
	TObjectPtr<UGridInventoryComponent> InventoryComponent;

	bool bIsSelectionListOpen = false;
	bool bIsClosingSelectionList = false;

	UFUNCTION()
	void RefreshMainSlot();

	UFUNCTION()
	void ToggleSelectionList();
	
	bool bOwnsMenuInputMode = false;

	void BindSelectionEntries();
	void UnbindSelectionEntries();
	void CloseSelectionList();

	UFUNCTION()
	void HandleMenuEntrySelected(int32 SelectedIndex);
	
	UPROPERTY(Transient, meta = (BindWidgetAnim))
	TObjectPtr<UWidgetAnimation> OpenSelectionAnimation;
	
	void FinalizeCloseSelectionList();

	UFUNCTION()
	void HandleCloseAnimationFinished();

	// 사용 금지 상태(아이템 BlockedOwnerTags)면 메인 아이콘을 회색으로 표시
	UPROPERTY(EditAnywhere, Category = "WH|QuickSlot")
	FLinearColor BlockedIconColor = FLinearColor(0.25f, 0.25f, 0.25f, 1.0f);

	FLinearColor DefaultIconColor = FLinearColor::White;
	FGameplayTagContainer MainBlockedTags;
	TWeakObjectPtr<UAbilitySystemComponent> OwnerAbilitySystem;
	FDelegateHandle OwnerTagChangedHandle;

	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	void BindOwnerAbilitySystem(APawn* Pawn);
	void UnbindOwnerAbilitySystem();
	void HandleOwnerTagChanged(const FGameplayTag Tag, int32 NewCount);
	void RefreshMainIconBlocked();
};