//WHRelicEntryWidget.cpp

#include "WHRelicEntryWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "InputCoreTypes.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GridInventoryUIComponent.h"
#include "WH/Item/Components/WHItemUseComponent.h"
#include "WH/Item/UI/WHInventoryScreenWidget.h"


#include "GridInventoryComponent.h"
#include "GridInventoryTypes.h"

#include "WH/Item/UI/RelicUI/WHRelicDragDropOperation.h"
#include "WH/Item/UI/TooltipUI/WHItemTooltipWidget.h"

#include "Engine/DataTable.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"

void UWHRelicEntryWidget::SetRelicEntry(
	const FWHRelicEntry& InEntry,
	UGridInventoryComponent* InInventoryComponent)
{
	InventoryComponent = InInventoryComponent;
	SetToolTip(nullptr);
	
	RelicInstanceId = InEntry.InstanceId;
	
	if (ItemIcon)
	{
		ItemIcon->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (ItemNameText)
	{
		ItemNameText->SetText(FText::FromName(InEntry.DefinitionId));
		ItemNameText->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	if (RemainingActivationsText)
	{
		const FText ActivationText =
			InEntry.RemainingActivations == INDEX_NONE
			? FText::FromString(TEXT("지속"))
			: FText::AsNumber(InEntry.RemainingActivations);

		RemainingActivationsText->SetText(ActivationText);
		RemainingActivationsText->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	if (EmptyText)
	{
		EmptyText->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (!InInventoryComponent)
	{
		return;
	}

	FGridItemDefinition Definition;

	if (!InInventoryComponent->ResolveDefinition(InEntry.DefinitionId,	Definition))
	{
		return;
	}

	if (ItemIcon)
	{
		ItemIcon->SetBrushFromTexture(Definition.Icon.LoadSynchronous());

		ItemIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	if (ItemNameText)
	{
		ItemNameText->SetText(Definition.DisplayName);
	}
}

void UWHRelicEntryWidget::SetEmpty()
{
	RelicInstanceId = FGuid();
	
	InventoryComponent = nullptr;
	SetToolTip(nullptr);

	if (ItemIcon)
	{
		ItemIcon->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (ItemNameText)
	{
		ItemNameText->SetText(FText::GetEmpty());
		ItemNameText->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (RemainingActivationsText)
	{
		RemainingActivationsText->SetText(FText::GetEmpty());
		RemainingActivationsText->SetVisibility(
			ESlateVisibility::Collapsed);
	}

	if (EmptyText)
	{
		EmptyText->SetText(FText::GetEmpty());
		EmptyText->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UWHRelicEntryWidget::SetSlotContext(UWHRelicComponent* InRelicComponent, int32 InEquipSlotIndex)
{
	RelicComponent = InRelicComponent;
	EquipSlotIndex = InEquipSlotIndex;

	AActor* RelicOwner = IsValid(RelicComponent)	? RelicComponent->GetOwner() : nullptr;

	InventoryComponent = IsValid(RelicOwner) ? RelicOwner->FindComponentByClass<UGridInventoryComponent>()	: nullptr;

	SetVisibility(ESlateVisibility::Visible);

	SetIsEnabled(IsValid(RelicComponent)	&& (EquipSlotIndex == INDEX_NONE || RelicComponent->IsRelicEquipSlotUnlocked(EquipSlotIndex)));
}

FReply UWHRelicEntryWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry,const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		UE_LOG(LogTemp,	Log, TEXT("[WHRelicUI] MouseDown Widget=%s Relic=%s Instance=%s Slot=%d"),	*GetName(),	*GetNameSafe(RelicComponent.Get()), *RelicInstanceId.ToString(), EquipSlotIndex);

		if (IsValid(RelicComponent) && RelicInstanceId.IsValid())
		{
			SetToolTip(nullptr);

			return FReply::Handled().DetectDrag(	TakeWidget(),	EKeys::LeftMouseButton);
		}
	}

	return Super::NativeOnMouseButtonDown( InGeometry, InMouseEvent);
}

FReply UWHRelicEntryWidget::NativeOnMouseButtonDoubleClick(
	const FGeometry& InGeometry,
	const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return Super::NativeOnMouseButtonDoubleClick(
			InGeometry, InMouseEvent);
	}

	if (!IsValid(RelicComponent) || !RelicInstanceId.IsValid())
	{
		return Super::NativeOnMouseButtonDoubleClick(
			InGeometry, InMouseEvent);
	}

	// 서버 응답으로 UI가 갱신될 수 있으므로 ID를 먼저 복사합니다.
	const FGuid ClickedInstanceId = RelicInstanceId;

	FWHRelicEntry CurrentEntry;
	if (!RelicComponent->FindRelic(ClickedInstanceId, CurrentEntry))
	{
		return FReply::Handled();
	}

	SetToolTip(nullptr);

	// 착용 중인 유물을 더블클릭하면 해제합니다.
	if (RelicComponent->IsRelicEquipped(ClickedInstanceId))
	{
		UE_LOG(LogTemp, Log,
			TEXT("[WHRelicUI] DoubleClick Unequip Item=%s Instance=%s"),
			*CurrentEntry.DefinitionId.ToString(),
			*ClickedInstanceId.ToString());

		RelicComponent->ServerUnequipRelic(ClickedInstanceId);
		return FReply::Handled();
	}

	AActor* RelicOwner = RelicComponent->GetOwner();
	UGridInventoryComponent* OwnedInventory = IsValid(RelicOwner)
		? RelicOwner->FindComponentByClass<UGridInventoryComponent>()
		: nullptr;

	const FWHItemDefinitionRowStruct* ItemRow =
		IsValid(OwnedInventory) && OwnedInventory->ItemDefinitions
		? OwnedInventory->ItemDefinitions
			->FindRow<FWHItemDefinitionRowStruct>(
				CurrentEntry.DefinitionId,
				TEXT("RelicDoubleClick"),
				false)
		: nullptr;

	if (!ItemRow)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[WHRelicUI] DoubleClick item definition missing. Item=%s"),
			*CurrentEntry.DefinitionId.ToString());

		return FReply::Handled();
	}

	const bool bUnlockRelic =
		ItemRow->RelicSettings.bUnlockBonusSlotOnEquip
		|| ItemRow->RelicSettings.EquipmentSlotUnlock
			!= EWHRelicEquipmentUnlockType::None;

	// 해금 유물은 빈 착용칸이 없어도 사용할 수 있습니다.
	// 서버가 해금 여부를 검사하고 성공한 경우에만 소비합니다.
	if (bUnlockRelic)
	{
		UE_LOG(LogTemp, Log,
			TEXT("[WHRelicUI] DoubleClick Unlock Item=%s Instance=%s"),
			*CurrentEntry.DefinitionId.ToString(),
			*ClickedInstanceId.ToString());

		RelicComponent->ServerEquipRelic(ClickedInstanceId, 0);
		return FReply::Handled();
	}

	// 일반 유물은 열려 있는 첫 번째 빈 칸에 착용합니다.
	const int32 AvailableSlotCount =
		RelicComponent->GetRelicEquipSlotCount();

	for (int32 SlotIndex = 0;
		SlotIndex < AvailableSlotCount;
		++SlotIndex)
	{
		FWHRelicEntry EquippedEntry;
		if (RelicComponent->GetRelicInEquipSlot(
			SlotIndex, EquippedEntry))
		{
			continue;
		}

		UE_LOG(LogTemp, Log,
			TEXT("[WHRelicUI] DoubleClick Equip Item=%s Instance=%s Slot=%d"),
			*CurrentEntry.DefinitionId.ToString(),
			*ClickedInstanceId.ToString(),
			SlotIndex);

		RelicComponent->ServerEquipRelic(
			ClickedInstanceId, SlotIndex);

		return FReply::Handled();
	}

	UE_LOG(LogTemp, Log,
		TEXT("[WHRelicUI] DoubleClick no empty equip slot. Item=%s"),
		*CurrentEntry.DefinitionId.ToString());

	return FReply::Handled();
}

void UWHRelicEntryWidget::NativeOnDragDetected(const FGeometry& InGeometry,	const FPointerEvent& InMouseEvent,	UDragDropOperation*& OutOperation)
{
	OutOperation = nullptr;

	if (!IsValid(RelicComponent) || !RelicInstanceId.IsValid())
	{
		return;
	}

	FWHRelicEntry CurrentEntry;

	if (!RelicComponent->FindRelic(RelicInstanceId, CurrentEntry))
	{
		return;
	}

	UWHRelicDragDropOperation* Drag =	NewObject<UWHRelicDragDropOperation>();

	Drag->SourceRelicComponent = RelicComponent;
	Drag->RelicInstanceId = RelicInstanceId;
	Drag->Pivot = EDragPivot::CenterCenter;

	// 원래 슬롯을 드래그 이미지로 옮기지 않고 별도 이미지를 만듭니다.
	if (ItemIcon && ItemIcon->GetBrush().GetResourceObject())
	{
		UImage* DragIcon = NewObject<UImage>(Drag);
		DragIcon->SetBrush(ItemIcon->GetBrush());
		DragIcon->SetDesiredSizeOverride(FVector2D(64.0f, 64.0f));
		DragIcon->SetVisibility(ESlateVisibility::HitTestInvisible);

		Drag->DefaultDragVisual = DragIcon;
	}
	else
	{
		// 아이콘이 없는 유물도 이름으로 드래그할 수 있습니다.
		UTextBlock* DragName = NewObject<UTextBlock>(Drag);

		DragName->SetText(ItemNameText? ItemNameText->GetText()	: FText::FromName(CurrentEntry.DefinitionId));
		if (ItemNameText)
		{
			// 슬롯 이름과 같은 글꼴로 (UI 본문 폰트)
			DragName->SetFont(ItemNameText->GetFont());
		}

		DragName->SetVisibility(ESlateVisibility::HitTestInvisible);
		Drag->DefaultDragVisual = DragName;
	}
	
	SetToolTip(nullptr);

	UE_LOG(LogTemp,	Log,TEXT("[WHRelicUI] DragStarted Instance=%s"),*RelicInstanceId.ToString());

	// 원본 슬롯은 변경하지 않습니다.
	// 실제 화면 변경은 서버 결과가 복제된 뒤 처리됩니다.
	OutOperation = Drag;
}

bool UWHRelicEntryWidget::NativeOnDrop(const FGeometry& InGeometry,const FDragDropEvent& InDragDropEvent,UDragDropOperation* InOperation)
{
	UE_LOG(LogTemp,Log,TEXT("[WHRelicUI] DropHit Widget=%s Slot=%d Operation=%s"),*GetName(),EquipSlotIndex,*GetNameSafe(InOperation));
	
	UWHRelicDragDropOperation* Drag =	Cast<UWHRelicDragDropOperation>(InOperation);

	if (!Drag
		|| !IsValid(RelicComponent)
		|| Drag->SourceRelicComponent.Get() != RelicComponent.Get()
		|| !Drag->RelicInstanceId.IsValid())
	{
		return Super::NativeOnDrop(	InGeometry,	InDragDropEvent,InOperation);
	}

	FWHRelicEntry SourceEntry;

	if (!RelicComponent->FindRelic(	Drag->RelicInstanceId,	SourceEntry))
	{
		return false;
	}

	if (EquipSlotIndex == INDEX_NONE)
	{
		// 보관 슬롯으로 드롭하면 해제합니다.
		// 이미 보관 중이라면 별도 변경은 하지 않습니다.
		if (RelicComponent->IsRelicEquipped(Drag->RelicInstanceId))
		{
			UE_LOG(	LogTemp,Log,TEXT("[WHRelicUI] RequestUnequip Instance=%s"),	*Drag->RelicInstanceId.ToString());	RelicComponent->ServerUnequipRelic(	Drag->RelicInstanceId);
		}

		return true;
	}

	if (EquipSlotIndex < 0	|| EquipSlotIndex >= RelicComponent->GetRelicEquipSlotCount())
	{
		return false;
	}

	UE_LOG(	LogTemp,Log,TEXT("[WHRelicUI] RequestEquip Instance=%s EquipSlot=%d"),	*Drag->RelicInstanceId.ToString(),	EquipSlotIndex);

	RelicComponent->ServerEquipRelic( Drag->RelicInstanceId, EquipSlotIndex); return true;
}

void UWHRelicEntryWidget::NativeOnDragCancelled(
	const FDragDropEvent& InDragDropEvent,	UDragDropOperation* InOperation)
{
	Super::NativeOnDragCancelled( InDragDropEvent, InOperation);

	SetToolTip(nullptr);

	UWHRelicDragDropOperation* Drag =	Cast<UWHRelicDragDropOperation>(InOperation);

	if (!Drag
		|| !IsValid(Drag->SourceRelicComponent.Get())
		|| !Drag->RelicInstanceId.IsValid()
		|| InDragDropEvent.GetEffectingButton()
			!= EKeys::LeftMouseButton
		|| InDragDropEvent.IsMouseButtonDown(EKeys::LeftMouseButton))
	{
		return;
	}

	APlayerController* PlayerController = GetOwningPlayer();

	APlayerState* PlayerState = PlayerController ? PlayerController->PlayerState.Get()	: nullptr;

	if (!IsValid(PlayerState))
	{
		return;
	}

	UWHRelicComponent* OwnedRelics =
		PlayerState->FindComponentByClass<UWHRelicComponent>();

	// 자신의 유물에 대해서만 요청합니다.
	if (!IsValid(OwnedRelics) || Drag->SourceRelicComponent.Get() != OwnedRelics)
	{
		return;
	}

	UGridInventoryUIComponent* InventoryUI = PlayerController->FindComponentByClass<UGridInventoryUIComponent>();

	UWHInventoryScreenWidget* Screen = InventoryUI	? Cast<UWHInventoryScreenWidget>(InventoryUI->Screen.Get())	: nullptr;

	if (!IsValid(Screen)	|| !InventoryUI->IsInputActive())
	{
		return;
	}

	UGridInventoryComponent* OwnedInventory =	PlayerState->FindComponentByClass<UGridInventoryComponent>();

	if (!IsValid(OwnedInventory) || Screen->Inventory.Get() != OwnedInventory)
	{
		return;
	}

	// 창 내부나 창이 닫힌 상태에서는 버리지 않습니다.
	if (!Screen->ShouldDropAtLocation(	InDragDropEvent.GetScreenSpacePosition()))
	{
		return;
	}

	UWHItemUseComponent* ItemUse =	PlayerController->FindComponentByClass<UWHItemUseComponent>();

	if (!IsValid(ItemUse))
	{
		UE_LOG(	LogTemp,Warning,TEXT("[WHRelicDropUI] WHItemUseComponent missing."));
		return;
	}

	// 위젯이 갱신돼도 드래그 시작 당시의 ID를 사용합니다.
	const FGuid DroppedInstanceId = Drag->RelicInstanceId;

	UE_LOG(LogTemp,	Log,TEXT("[WHRelicDropUI] Request Instance=%s"),*DroppedInstanceId.ToString());

	ItemUse->RequestDropRelic(DroppedInstanceId);
}

void UWHRelicEntryWidget::SetLocked(bool bInLocked)
{
	SetIsEnabled(!bInLocked);
	SetRenderOpacity(bInLocked ? 0.45f : 1.0f);

	if (bInLocked)
	{
		SetEmpty();
	}
}

void UWHRelicEntryWidget::NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseEnter(InGeometry, InMouseEvent);

	SetToolTip(nullptr);

	if (!IsValid(RelicComponent) || !RelicInstanceId.IsValid())
	{
		return;
	}

	if (!ItemTooltipWidgetClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHRelicUI] ItemTooltipWidgetClass is not assigned."));
		return;
	}

	if (!IsValid(InventoryComponent))
	{
		AActor* RelicOwner = RelicComponent->GetOwner();

		InventoryComponent = IsValid(RelicOwner) ? RelicOwner->FindComponentByClass<UGridInventoryComponent>() : nullptr;
	}

	FWHRelicEntry CurrentEntry;

	if (!IsValid(InventoryComponent) || !GetOwningPlayer() || !RelicComponent->FindRelic(RelicInstanceId, CurrentEntry))
	{
		return;
	}

	UWHItemTooltipWidget* Tooltip =	CreateWidget<UWHItemTooltipWidget>(GetOwningPlayer(), ItemTooltipWidgetClass);

	if (Tooltip && Tooltip->SetRelic(InventoryComponent, CurrentEntry, RelicComponent->IsRelicEquipped(RelicInstanceId)))
	{
		SetToolTip(Tooltip);
	}
}

void UWHRelicEntryWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	SetToolTip(nullptr);
	Super::NativeOnMouseLeave(InMouseEvent);
}

void UWHRelicEntryWidget::NativeDestruct()
{
	SetToolTip(nullptr);
	InventoryComponent = nullptr;

	Super::NativeDestruct();
}