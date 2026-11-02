#include "WHRelicStorageWidget.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Font.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GridInventoryComponent.h"
#include "Styling/CoreStyle.h"
#include "WH/Item/Components/WHRelicComponent.h"
#include "WH/Item/UI/RelicUI/WHRelicDragDropOperation.h"
#include "WH/Item/UI/RelicUI/WHRelicEntryWidget.h"
#include "WH/UI/Core/WHUIManagerSubsystem.h"
#include "WH/UI/Core/WHUISettings.h"

#define LOCTEXT_NAMESPACE "WHRelicStorage"

namespace
{
	// 솔로 등반 확인창과 같은 톤
	const FLinearColor BackgroundColor(FColor(0x0A, 0x09, 0x08, 0xF2));
	const FLinearColor AccentColor(FColor(0xA8, 0x90, 0x60));
	const FLinearColor TextColor(FColor(0xDA, 0xD3, 0xC5));
	const FLinearColor SubTextColor(FColor(0xB8, 0xB0, 0xA2));

	constexpr int32 StorageColumns = 5;

	UTextBlock* MakeText(UWidgetTree* Tree, int32 Size, FName Typeface, const FLinearColor& Color, const FText& Text)
	{
		UTextBlock* Block = Tree->ConstructWidget<UTextBlock>();
		const UFont* Font = GetDefault<UWHUISettings>()->RunStartPromptFont.LoadSynchronous();
		Block->SetFont(Font ? FSlateFontInfo(Font, Size, Typeface) : FCoreStyle::GetDefaultFontStyle("Regular", Size));
		Block->SetColorAndOpacity(FSlateColor(Color));
		Block->SetText(Text);
		return Block;
	}
}

UWHRelicStorageWidget::UWHRelicStorageWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	RelicEntryWidgetClass = TSoftClassPtr<UWHRelicEntryWidget>(FSoftObjectPath(TEXT("/Game/WH/UI/InventoryUI/RelicParts/WBP_WHRelicEntry.WBP_WHRelicEntry_C")));
	SetIsFocusable(true);
}

void UWHRelicStorageWidget::Toggle(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController())
	{
		return;
	}
	UWHUIManagerSubsystem* UIManager = ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(PC->GetLocalPlayer());
	if (!UIManager)
	{
		return;
	}

	TArray<UUserWidget*> Open;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PC, Open, StaticClass(), true);
	if (Open.Num() > 0)
	{
		for (UUserWidget* Widget : Open)
		{
			UIManager->PopWidget(Widget);
		}
		return;
	}
	UIManager->PushWidget(EWHUILayerType::Menu, StaticClass());
}

void UWHRelicStorageWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildLayout();
}

void UWHRelicStorageWidget::BuildLayout()
{
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return;
	}

	// 게임 화면 위 가운데에 창 하나 (뒤는 어둡게 하지 않는다: 창 밖에 놓으면 바닥에 버린다)
	UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>();
	WidgetTree->RootWidget = Root;

	Panel = WidgetTree->ConstructWidget<UBorder>();
	Panel->SetBrush(FSlateRoundedBoxBrush(BackgroundColor, 0.f, AccentColor.CopyWithNewOpacity(0.4f), 1.f));
	Panel->SetPadding(FMargin(28.f, 24.f));
	if (UOverlaySlot* PanelSlot = Root->AddChildToOverlay(Panel))
	{
		PanelSlot->SetHorizontalAlignment(HAlign_Right);
		PanelSlot->SetPadding(FMargin(0.f, 0.f, 48.f, 0.f));
		PanelSlot->SetVerticalAlignment(VAlign_Center);
	}

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Panel->SetContent(Column);

	// 제목 + 보관 개수
	UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Header);
	if (UHorizontalBoxSlot* TitleSlot = Header->AddChildToHorizontalBox(MakeText(WidgetTree, 20, TEXT("Medium"), TextColor, LOCTEXT("Title", "유물 보관함"))))
	{
		TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TitleSlot->SetVerticalAlignment(VAlign_Bottom);
	}
	CountText = MakeText(WidgetTree, 14, TEXT("Light"), SubTextColor, FText::GetEmpty());
	if (UHorizontalBoxSlot* CountSlot = Header->AddChildToHorizontalBox(CountText))
	{
		CountSlot->SetVerticalAlignment(VAlign_Bottom);
	}

	auto AddLabel = [this, Column](const FText& Text, float TopPadding)
	{
		if (UVerticalBoxSlot* LabelSlot = Column->AddChildToVerticalBox(MakeText(WidgetTree, 13, TEXT("Light"), AccentColor, Text)))
		{
			LabelSlot->SetPadding(FMargin(0.f, TopPadding, 0.f, 8.f));
		}
	};

	// 착용칸 5개
	AddLabel(LOCTEXT("Equipped", "착용"), 18.f);
	UHorizontalBox* EquipBox = WidgetTree->ConstructWidget<UHorizontalBox>();
	EquipRow = EquipBox;
	Column->AddChildToVerticalBox(EquipBox);

	// 보관함 5x4
	AddLabel(LOCTEXT("Storage", "보관함"), 20.f);
	StorageGrid = WidgetTree->ConstructWidget<UUniformGridPanel>();
	StorageGrid->SetSlotPadding(FMargin(3.f));
	StorageGrid->SetMinDesiredSlotWidth(SlotSize);
	StorageGrid->SetMinDesiredSlotHeight(SlotSize);
	Column->AddChildToVerticalBox(StorageGrid);

	if (UVerticalBoxSlot* HintSlot = Column->AddChildToVerticalBox(MakeText(WidgetTree, 12, TEXT("Light"), SubTextColor,
		LOCTEXT("Hint", "끌어서 착용·해제 · 더블클릭 착용 · 창 밖에 놓으면 버리기"))))
	{
		HintSlot->SetPadding(FMargin(0.f, 16.f, 0.f, 0.f));
		HintSlot->SetHorizontalAlignment(HAlign_Center);
	}
}

void UWHRelicStorageWidget::CreateSlots()
{
	if (EquipSlots.Num() > 0 || !GetOwningPlayer())
	{
		return;
	}
	const TSubclassOf<UWHRelicEntryWidget> EntryClass = RelicEntryWidgetClass.LoadSynchronous();
	if (!EntryClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHRelicStorage] Relic entry widget class missing"));
		return;
	}

	auto MakeSlot = [this, EntryClass]() -> USizeBox*
	{
		USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>();
		Box->SetWidthOverride(SlotSize);
		Box->SetHeightOverride(SlotSize);
		UWHRelicEntryWidget* Entry = CreateWidget<UWHRelicEntryWidget>(GetOwningPlayer(), EntryClass);
		Box->SetContent(Entry);
		return Box;
	};

	UHorizontalBox* EquipBox = Cast<UHorizontalBox>(EquipRow);
	for (int32 Index = 0; Index < UWHRelicComponent::RelicEquipSlotCount; ++Index)
	{
		USizeBox* Box = MakeSlot();
		EquipSlots.Add(Cast<UWHRelicEntryWidget>(Box->GetContent()));
		if (UHorizontalBoxSlot* BoxSlot = EquipBox->AddChildToHorizontalBox(Box))
		{
			BoxSlot->SetPadding(FMargin(3.f));
		}
	}

	for (int32 Index = 0; Index < UWHRelicComponent::MaxStoredRelicCount; ++Index)
	{
		USizeBox* Box = MakeSlot();
		StorageSlots.Add(Cast<UWHRelicEntryWidget>(Box->GetContent()));
		StorageGrid->AddChildToUniformGrid(Box, Index / StorageColumns, Index % StorageColumns);
	}
}

void UWHRelicStorageWidget::NativeConstruct()
{
	Super::NativeConstruct();
	CreateSlots();
	ResolveComponents();
	Refresh();
	SetKeyboardFocus();
}

void UWHRelicStorageWidget::NativeDestruct()
{
	if (RelicComponent)
	{
		RelicComponent->OnRelicsChanged.RemoveDynamic(this, &ThisClass::Refresh);
	}
	RelicComponent = nullptr;
	InventoryComponent = nullptr;
	Super::NativeDestruct();
}

void UWHRelicStorageWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if ((!RelicComponent || !InventoryComponent) && ResolveComponents())
	{
		Refresh();
	}
}

bool UWHRelicStorageWidget::ResolveComponents()
{
	if (RelicComponent && InventoryComponent)
	{
		return true;
	}
	const APlayerController* PC = GetOwningPlayer();
	APlayerState* PS = PC ? PC->PlayerState.Get() : nullptr;
	if (!PS)
	{
		return false;
	}
	RelicComponent = PS->FindComponentByClass<UWHRelicComponent>();
	InventoryComponent = PS->FindComponentByClass<UGridInventoryComponent>();
	if (RelicComponent)
	{
		RelicComponent->OnRelicsChanged.AddUniqueDynamic(this, &ThisClass::Refresh);
	}
	return RelicComponent && InventoryComponent;
}

void UWHRelicStorageWidget::Refresh()
{
	const bool bReady = RelicComponent && InventoryComponent;

	for (int32 Index = 0; Index < EquipSlots.Num(); ++Index)
	{
		UWHRelicEntryWidget* Entry = EquipSlots[Index];
		if (!Entry)
		{
			continue;
		}
		Entry->SetSlotContext(RelicComponent, Index);
		Entry->SetEmpty();
		FWHRelicEntry Equipped;
		if (bReady && RelicComponent->GetRelicInEquipSlot(Index, Equipped))
		{
			Entry->SetRelicEntry(Equipped, InventoryComponent);
		}
	}

	const TArray<FWHRelicEntry> Stored = bReady ? RelicComponent->GetStoredRelics() : TArray<FWHRelicEntry>();
	for (int32 Index = 0; Index < StorageSlots.Num(); ++Index)
	{
		UWHRelicEntryWidget* Entry = StorageSlots[Index];
		if (!Entry)
		{
			continue;
		}
		Entry->SetSlotContext(RelicComponent, INDEX_NONE);
		if (Stored.IsValidIndex(Index))
		{
			Entry->SetRelicEntry(Stored[Index], InventoryComponent);
		}
		else
		{
			Entry->SetEmpty();
		}
	}

	if (CountText)
	{
		CountText->SetText(FText::Format(LOCTEXT("Count", "{0} / {1}"), Stored.Num(), UWHRelicComponent::MaxStoredRelicCount));
	}
}

bool UWHRelicStorageWidget::NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
	const FVector2D ScreenPos = InDragDropEvent.GetScreenSpacePosition();

	// 창 밖: 처리하지 않는다 → 칸 위젯의 드래그 취소에서 바닥에 버린다
	if (!Panel || !Panel->GetCachedGeometry().IsUnderLocation(ScreenPos))
	{
		return false;
	}

	// 보관함 칸 사이(빈 틈)에 놓아도 해제로 친다. 창의 다른 곳은 아무 일 없이 받는다
	const UWHRelicDragDropOperation* Drag = Cast<UWHRelicDragDropOperation>(InOperation);
	if (Drag && RelicComponent && Drag->SourceRelicComponent.Get() == RelicComponent
		&& StorageGrid && StorageGrid->GetCachedGeometry().IsUnderLocation(ScreenPos)
		&& RelicComponent->IsRelicEquipped(Drag->RelicInstanceId))
	{
		RelicComponent->ServerUnequipRelic(Drag->RelicInstanceId);
	}
	return true;
}

FReply UWHRelicStorageWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		Close();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UWHRelicStorageWidget::Close()
{
	if (UWHUIManagerSubsystem* UIManager = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<UWHUIManagerSubsystem>() : nullptr)
	{
		UIManager->PopWidget(this);
	}
	else
	{
		RemoveFromParent();
	}
}

#undef LOCTEXT_NAMESPACE
