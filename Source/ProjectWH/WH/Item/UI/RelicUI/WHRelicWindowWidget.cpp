//WHRelicWindowWidget.cpp

#include "WHRelicWindowWidget.h"

#include "Components/UniformGridPanel.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

#include "GridInventoryComponent.h"

#include "WH/Item/Components/WHRelicComponent.h"
#include "WH/Item/UI/RelicUI/WHRelicEntryWidget.h"
#include "WH/Item/UI/RelicUI/WHRelicDragDropOperation.h"

#include "Blueprint/WidgetTree.h"

void UWHRelicWindowWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (APlayerController* PlayerController = GetOwningPlayer())
	{
		if (APlayerState* PlayerState =
			PlayerController->PlayerState)
		{
			RelicComponent =
				PlayerState->FindComponentByClass<
					UWHRelicComponent>();

			InventoryComponent =
				PlayerState->FindComponentByClass<
					UGridInventoryComponent>();
		}
	}

	if (RelicComponent)
	{
		RelicComponent->OnRelicsChanged.AddUniqueDynamic(
			this,
			&ThisClass::RefreshRelics);
	}

	RefreshRelics();
}

void UWHRelicWindowWidget::NativeDestruct()
{
	if (RelicComponent)
	{
		RelicComponent->OnRelicsChanged.RemoveDynamic(
			this,
			&ThisClass::RefreshRelics);
	}

	InventoryComponent = nullptr;
	RelicComponent = nullptr;

	Super::NativeDestruct();
}

void UWHRelicWindowWidget::RefreshRelics()
{
	if (!IsValid(RelicComponent) || !IsValid(InventoryComponent))
	{
		if (APlayerController* PlayerController = GetOwningPlayer())
		{
			if (APlayerState* PlayerState = PlayerController->PlayerState)
			{
				RelicComponent =
					PlayerState->FindComponentByClass<UWHRelicComponent>();

				InventoryComponent =
					PlayerState->FindComponentByClass<UGridInventoryComponent>();

				if (IsValid(RelicComponent))
				{
					RelicComponent->OnRelicsChanged.AddUniqueDynamic(
						this,
						&ThisClass::RefreshRelics);
				}
			}
		}
	}

	// 착용칸은 WBP에 이미 배치되어 있습니다.
	// 생성하거나 제거하지 않고 내용만 갱신합니다.
	if (PanelType == EWHRelicPanelType::Equipment)
	{
		RefreshEquipmentSlots(false);
		return;
	}

	if (!RelicGrid)
	{
		UE_LOG(
			LogTemp,
			Warning,
			TEXT("[WHRelicUI] Missing panel: RelicGrid"));
		return;
	}

	RelicGrid->ClearChildren();

	if (!IsValid(RelicComponent)
		|| !IsValid(InventoryComponent)
		|| !RelicEntryWidgetClass
		|| !GetOwningPlayer())
	{
		return;
	}

	// 보관 영역에는 착용하지 않은 유물만 표시합니다.
	const TArray<FWHRelicEntry> StoredRelics =
		RelicComponent->GetStoredRelics();

	const int32 SafeColumnCount = FMath::Max(1, ColumnCount);

	// 보유 유물과 빈 슬롯 하나를 표시할 만큼 줄을 만듭니다.
	// 최대 보유 개수를 제한하는 값이 아닙니다.
	const int32 DisplayRowCount = FMath::Max(
		1,
		FMath::DivideAndRoundUp(
			StoredRelics.Num() + 1,
			SafeColumnCount));

	const int32 DisplaySlotCount =
		DisplayRowCount * SafeColumnCount;

	for (int32 StorageIndex = 0;
		StorageIndex < DisplaySlotCount;
		++StorageIndex)
	{
		UWHRelicEntryWidget* EntryWidget =
			CreateWidget<UWHRelicEntryWidget>(
				GetOwningPlayer(),
				RelicEntryWidgetClass);

		if (!EntryWidget)
		{
			continue;
		}

		EntryWidget->SetSlotContext(
			RelicComponent,
			INDEX_NONE);

		if (StoredRelics.IsValidIndex(StorageIndex))
		{
			EntryWidget->SetRelicEntry(
				StoredRelics[StorageIndex],
				InventoryComponent);
		}
		else
		{
			EntryWidget->SetEmpty();
		}

		RelicGrid->AddChildToUniformGrid(
			EntryWidget,
			StorageIndex / SafeColumnCount,
			StorageIndex % SafeColumnCount);
	}
}

bool UWHRelicWindowWidget::NativeOnDrop(
	const FGeometry& InGeometry,
	const FDragDropEvent& InDragDropEvent,
	UDragDropOperation* InOperation)
{
	// 착용 영역의 배경은 보관함으로 취급하지 않습니다.
	// 착용 요청은 각 착용 슬롯의 NativeOnDrop에서 처리합니다.
	if (PanelType != EWHRelicPanelType::Storage)
	{
		return Super::NativeOnDrop(
			InGeometry,
			InDragDropEvent,
			InOperation);
	}
	
	UWHRelicDragDropOperation* Drag =
		Cast<UWHRelicDragDropOperation>(InOperation);

	if (!Drag
		|| !IsValid(RelicComponent)
		|| !RelicGrid
		|| Drag->SourceRelicComponent.Get() != RelicComponent.Get()
		|| !Drag->RelicInstanceId.IsValid())
	{
		return Super::NativeOnDrop(
			InGeometry,
			InDragDropEvent,
			InOperation);
	}

	if (!RelicGrid->GetCachedGeometry().IsUnderLocation(
		InDragDropEvent.GetScreenSpacePosition()))
	{
		return false;
	}

	FWHRelicEntry SourceEntry;

	if (!RelicComponent->FindRelic(
		Drag->RelicInstanceId,
		SourceEntry))
	{
		return false;
	}

	if (RelicComponent->IsRelicEquipped(Drag->RelicInstanceId))
	{
		UE_LOG(
			LogTemp,
			Log,
			TEXT("[WHRelicUI] RequestUnequip Instance=%s"),
			*Drag->RelicInstanceId.ToString());

		RelicComponent->ServerUnequipRelic(
			Drag->RelicInstanceId);
	}

	return true;
}

void UWHRelicWindowWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

	if (IsDesignTime())
	{
		RefreshDesignerPreview();
	}
}

void UWHRelicWindowWidget::RefreshDesignerPreview()
{
	// 착용칸은 Designer에 직접 놓은 위젯을 사용합니다.
	if (PanelType == EWHRelicPanelType::Equipment)
	{
		RefreshEquipmentSlots(true);
		return;
	}

	if (!WidgetTree || !RelicEntryWidgetClass || !RelicGrid)
	{
		return;
	}

	RelicGrid->ClearChildren();

	const int32 PreviewColumns = FMath::Max(1, ColumnCount);

	// 보관함 배치 확인용 한 줄입니다.
	// 실제 보유량이나 최대 보유량을 의미하지 않습니다.
	for (int32 PreviewIndex = 0;
		PreviewIndex < PreviewColumns;
		++PreviewIndex)
	{
		UWHRelicEntryWidget* EntryWidget =
			WidgetTree->ConstructWidget<UWHRelicEntryWidget>(
				RelicEntryWidgetClass);

		if (!EntryWidget)
		{
			continue;
		}

#if WITH_EDITOR
		EntryWidget->SetDesignerFlags(GetDesignerFlags());
#endif

		EntryWidget->SetSlotContext(nullptr, INDEX_NONE);
		EntryWidget->SetEmpty();
		EntryWidget->SetLocked(false);

		RelicGrid->AddChildToUniformGrid(
			EntryWidget,
			0,
			PreviewIndex);
	}
}

void UWHRelicWindowWidget::NativeTick(
	const FGeometry& MyGeometry,
	float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// 클라이언트에서 PlayerState가 위젯 생성보다 늦게 준비되는 경우 재연결합니다.
	if (!IsDesignTime()
		&& (!IsValid(RelicComponent) || !IsValid(InventoryComponent)))
	{
		RefreshRelics();
	}
}

void UWHRelicWindowWidget::RefreshEquipmentSlots(bool bDesignerPreview)
{
	if (WidgetTree)
	{
		if (!RelicEquipSlot0)
		{
			RelicEquipSlot0 = Cast<UWHRelicEntryWidget>(
				WidgetTree->FindWidget(TEXT("RelicEquipSlot0")));
		}

		if (!RelicEquipSlot1)
		{
			RelicEquipSlot1 = Cast<UWHRelicEntryWidget>(
				WidgetTree->FindWidget(TEXT("RelicEquipSlot1")));
		}

		if (!RelicEquipSlot2)
		{
			RelicEquipSlot2 = Cast<UWHRelicEntryWidget>(
				WidgetTree->FindWidget(TEXT("RelicEquipSlot2")));
		}

		if (!RelicEquipSlot3)
		{
			RelicEquipSlot3 = Cast<UWHRelicEntryWidget>(
				WidgetTree->FindWidget(TEXT("RelicEquipSlot3")));
		}
	}
	
	UWHRelicEntryWidget* EquipWidgets[] =
	{
		RelicEquipSlot0.Get(),
		RelicEquipSlot1.Get(),
		RelicEquipSlot2.Get(),
		RelicEquipSlot3.Get()
	};

	const bool bSourcesReady =
		IsValid(RelicComponent) && IsValid(InventoryComponent);

	for (int32 EquipIndex = 0; EquipIndex < 4; ++EquipIndex)
	{
		UWHRelicEntryWidget* EntryWidget = EquipWidgets[EquipIndex];

		if (!EntryWidget)
		{
			if (!bDesignerPreview)
			{
				UE_LOG(
					LogTemp,
					Warning,
					TEXT("[WHRelicUI] Missing widget: RelicEquipSlot%d"),
					EquipIndex);
			}

			continue;
		}

		EntryWidget->SetSlotContext(
			bDesignerPreview ? nullptr : RelicComponent.Get(),
			EquipIndex);

		EntryWidget->SetEmpty();

		const bool bSlotUnlocked = bDesignerPreview
			? EquipIndex < 3
			: bSourcesReady
				&& RelicComponent->IsRelicEquipSlotUnlocked(EquipIndex);

		if (!bDesignerPreview && bSourcesReady && bSlotUnlocked)
		{
			FWHRelicEntry EquippedEntry;

			if (RelicComponent->GetRelicInEquipSlot(
				EquipIndex,
				EquippedEntry))
			{
				EntryWidget->SetRelicEntry(
					EquippedEntry,
					InventoryComponent);
			}
		}

		EntryWidget->SetLocked(!bSlotUnlocked);

		const bool bHideBonusSlot =
			EquipIndex == 3
			&& !bSlotUnlocked
			&& !bShowLockedBonusSlot;

		EntryWidget->SetVisibility(
			bHideBonusSlot
			? ESlateVisibility::Collapsed
			: ESlateVisibility::Visible);
	}
}