//WHItemTooltipWidget.cpp

#include "WHItemTooltipWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "GameFramework/Actor.h"
#include "Components/RichTextBlock.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"

#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"
#include "GridInventoryTypes.h"

#include "WH/Item/Types/WHItemDefinitionRowStruct.h"
#include "WH/Item/Types/WHItemRarityType.h"
#include "WH/Item/Settings/WHItemPriceProjectSettings.h"
#include "WH/Item/Components/WHItemInstanceStatsComponent.h"
#include "WH/Item/Types/WHItemRarityStyle.h"
#include "WH/Item/Components/WHRelicComponent.h"
#include "WH/Item/Components/SetSynergy/WHSetSynergyComponent.h"

namespace WHItemTooltip
{
	FString EscapeRichText(const FString& Text)
	{
		FString Escaped = Text;
		Escaped.ReplaceInline(TEXT("&"), TEXT("&amp;"));
		Escaped.ReplaceInline(TEXT("\""), TEXT("&quot;"));
		Escaped.ReplaceInline(TEXT("<"), TEXT("&lt;"));
		Escaped.ReplaceInline(TEXT(">"), TEXT("&gt;"));
		return Escaped;
	}

	FText GetRarityText(EWHItemRarityType Rarity)
	{
		switch (Rarity)
		{
		case EWHItemRarityType::Common:
			return FText::FromString(TEXT("일반"));

		case EWHItemRarityType::Uncommon:
			return FText::FromString(TEXT("고급"));

		case EWHItemRarityType::Rare:
			return FText::FromString(TEXT("희귀"));

		case EWHItemRarityType::Epic:
			return FText::FromString(TEXT("영웅"));

		case EWHItemRarityType::Legendary:
			return FText::FromString(TEXT("전설"));

		default:
			return FText::GetEmpty();
		}
	}
}

void UWHItemTooltipWidget::SetItem(	UGridInventoryComponent* InInventory,FGuid InInstanceId)
{
	UnbindStatSources();
	RefreshDescriptionTexts(nullptr);

	ObservedInventory = InInventory;
	ObservedInstanceId = InInstanceId;
	RefreshSetSynergyText();

	BindStatSources();
	
	if (!InInventory || !InInventory->ItemDefinitions)
	{
		return;
	}

	FGridInventorySlot InventorySlot;

	if (!InInventory->GetSlot(InInstanceId, InventorySlot)
		|| !InventorySlot.Item)
	{
		return;
	}

	const FName DefinitionId = InventorySlot.Item->GetDefinitionId();

	const FWHItemDefinitionRowStruct* ItemRow =
		InInventory->ItemDefinitions
			->FindRow<FWHItemDefinitionRowStruct>(
				DefinitionId,
				TEXT("ItemTooltip"));

	if (!ItemRow)
	{
		return;
	}

	FGridItemDefinition Definition;

	const bool bResolved =
		InInventory->ResolveDefinition(
			DefinitionId,
			Definition);

	if (ItemIcon)
	{
		UTexture2D* IconTexture =
			bResolved
			? Definition.Icon.LoadSynchronous()
			: nullptr;

		ItemIcon->SetBrushFromTexture(
			IconTexture,
			true);

		ItemIcon->SetVisibility(IconTexture	? ESlateVisibility::HitTestInvisible: ESlateVisibility::Collapsed);
	}

	if (ItemNameText)
	{
		ItemNameText->SetText(bResolved	? Definition.DisplayName	: FText::FromName(DefinitionId));
	}

	if (RarityText)
	{
		RarityText->SetText(WHItemTooltip::GetRarityText(ItemRow->Rarity));
	}

	RefreshDescriptionTexts(ItemRow);

	if (SellPriceText)
	{
		const UWHItemPriceProjectSettings* PriceSettings =	GetDefault<UWHItemPriceProjectSettings>();

		const UWHItemPriceRulesDataAsset* PriceRules =	PriceSettings ? PriceSettings->GetItemPriceRules()	: nullptr;

		const int32 CalculatedSellPrice = PriceRules ? PriceRules->CalculateSellPrice(*ItemRow)	: 0;

		SellPriceText->SetText(
			CalculatedSellPrice > 0
			? FText::Format(FText::FromString(TEXT("판매가: {0}")), FText::AsNumber(CalculatedSellPrice))
			: FText::FromString(TEXT("판매 불가")));
	}

	if (QuantityText)
	{
		QuantityText->SetText( FText::Format(FText::FromString( TEXT("보유 수량: {0}")), FText::AsNumber(InventorySlot.Item->GetQuantity())));
	}

	RefreshStatText();
}

void UWHItemTooltipWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 툴팁의 Slate 위젯이 다시 만들어지는 경우에도 연결합니다.
	BindStatSources();
	RefreshStatText();
}

void UWHItemTooltipWidget::NativeDestruct()
{
	UnbindStatSources();
	Super::NativeDestruct();
}

void UWHItemTooltipWidget::BindStatSources()
{
	if (!IsValid(ObservedInventory))
	{
		return;
	}

	ObservedInventory->OnInventoryChanged.AddUniqueDynamic(
		this,
		&ThisClass::RefreshStatText);

	AActor* InventoryOwner = ObservedInventory->GetOwner();

	UWHItemInstanceStatsComponent* NewStats = IsValid(InventoryOwner)
		? InventoryOwner->FindComponentByClass<UWHItemInstanceStatsComponent>()
		: nullptr;

	if (ObservedStats != NewStats)
	{
		if (IsValid(ObservedStats))
		{
			ObservedStats->OnItemStatsChanged.RemoveDynamic(
				this,
				&ThisClass::RefreshStatText);
		}

		ObservedStats = NewStats;
	}

	if (IsValid(ObservedStats))
	{
		ObservedStats->OnItemStatsChanged.AddUniqueDynamic(
			this,
			&ThisClass::RefreshStatText);
	}
	UWHSetSynergyComponent* NewSetSynergy = IsValid(InventoryOwner)
		? InventoryOwner->FindComponentByClass<UWHSetSynergyComponent>() : nullptr;
	if (ObservedSetSynergy != NewSetSynergy && IsValid(ObservedSetSynergy))
	{
		ObservedSetSynergy->OnSetSynergiesChanged.RemoveDynamic(this, &ThisClass::RefreshStatText);
	}
	ObservedSetSynergy = NewSetSynergy;
	if (IsValid(ObservedSetSynergy))
	{
		ObservedSetSynergy->OnSetSynergiesChanged.AddUniqueDynamic(this, &ThisClass::RefreshStatText);
	}
}

void UWHItemTooltipWidget::UnbindStatSources()
{
	if (IsValid(ObservedInventory))
	{
		ObservedInventory->OnInventoryChanged.RemoveDynamic(
			this,
			&ThisClass::RefreshStatText);
	}

	if (IsValid(ObservedStats))
	{
		ObservedStats->OnItemStatsChanged.RemoveDynamic(
			this,
			&ThisClass::RefreshStatText);
	}

	ObservedStats = nullptr;
	if (IsValid(ObservedSetSynergy))
	{
		ObservedSetSynergy->OnSetSynergiesChanged.RemoveDynamic(this, &ThisClass::RefreshStatText);
	}
	ObservedSetSynergy = nullptr;
}

void UWHItemTooltipWidget::RefreshStatText()
{
	BindStatSources();
	RefreshEquipmentInfo();
	RefreshSetSynergyText();

	if (!StatsText)
	{
		return;
	}
	
	StatsText->SetText(FText::GetEmpty());
	StatsText->SetVisibility(ESlateVisibility::Collapsed);

	if (!IsValid(ObservedInventory)
		|| !ObservedInstanceId.IsValid()
		|| !ObservedInventory->ItemDefinitions)
	{
		return;
	}

	FGridInventorySlot InventorySlot;

	if (!ObservedInventory->GetSlot(ObservedInstanceId, InventorySlot)
		|| !IsValid(InventorySlot.Item.Get()))
	{
		return;
	}

	const FWHItemDefinitionRowStruct* ItemRow =
		ObservedInventory->ItemDefinitions
			->FindRow<FWHItemDefinitionRowStruct>(
				InventorySlot.Item->GetDefinitionId(),
				TEXT("TooltipStats"));

	if (!ItemRow)
	{
		return;
	}

		// 소비 아이템과 옵션 없는 장비도 기본 희귀도 이름색을 사용.
		// 옵션 정보가 준비되지 않은 경우에도 이 색이 유지됨.
	if (ItemNameText)
	{
		ItemNameText->SetColorAndOpacity(
			FSlateColor(
				WHItemRarityStyle::GetBaseColor(ItemRow->Rarity)));
	}

	if (ItemRow->EquipmentType == EGridEquipmentSlot::None
		|| ItemRow->EquipmentStats.IsEmpty())
	{
		return;
	}

		// 옵션 컴포넌트가 나중에 확인되는 경우에도 연결을 재확인.
	BindStatSources();

	if (!IsValid(ObservedStats))
	{
		StatsText->SetText(
			NSLOCTEXT("WHItemTooltip", "StatsUnavailable", "옵션 정보 미확인"));
		StatsText->SetVisibility(ESlateVisibility::HitTestInvisible);
		return;
	}

	const TArray<FWHItemStatDisplayStruct> DisplayStats =
		ObservedStats->GetStatDisplay(ObservedInstanceId);

	if (DisplayStats.IsEmpty())
	{
		StatsText->SetText(
			NSLOCTEXT("WHItemTooltip", "StatsUnavailable", "옵션 정보 미확인"));
		StatsText->SetVisibility(ESlateVisibility::HitTestInvisible);
		return;
	}

	// 이름색은 모든 옵션이 준비됐을 때만 변경합니다.
	int64 TotalBonus = 0;
	bool bAllStatsReady = true;

	for (const FWHItemStatDisplayStruct& Display : DisplayStats)
	{
		if (!Display.bReady)
		{
			bAllStatsReady = false;
			break;
		}

		TotalBonus += static_cast<int64>(Display.Bonus);
	}

	if (ItemNameText)
	{
		ItemNameText->SetColorAndOpacity(
			FSlateColor(
				WHItemRarityStyle::GetNameColor(
					ItemRow->Rarity,
					bAllStatsReady ? TotalBonus : 0)));
	}

	// 표시 이름에 특수문자가 있어도 RichText 태그로 해석되지 않도록 합니다.
	const auto EscapeRichText = [](const FString& Text) -> FString
	{
		FString Escaped = Text;
		Escaped.ReplaceInline(TEXT("&"), TEXT("&amp;"));
		Escaped.ReplaceInline(TEXT("\""), TEXT("&quot;"));
		Escaped.ReplaceInline(TEXT("<"), TEXT("&lt;"));
		Escaped.ReplaceInline(TEXT(">"), TEXT("&gt;"));
		return Escaped;
	};

	TArray<FText> Lines;
	Lines.Reserve(DisplayStats.Num());

	for (const FWHItemStatDisplayStruct& Display : DisplayStats)
	{
		if (Display.bReady && FMath::IsNearlyZero(Display.BaseValue) && Display.Bonus == 0)
		{
			continue;
		}
		// 추가값 0과 미확인 문구는 기본 글자색으로 표시합니다.
		if (!Display.bReady || Display.Bonus == 0)
		{
			Lines.Add(
				FText::FromString(
					EscapeRichText(Display.Text.ToString())));
			continue;
		}

		const FText SafeDisplayName = FText::FromString(
			EscapeRichText(Display.DisplayName.ToString()));
		const bool bPercent = Display.StatTag.GetTagName() == FName(TEXT("Data.Equipment.MoveSpeed"));
		const FText BaseText = bPercent
			? FText::Format(NSLOCTEXT("WHItemStats", "PercentStatValue", "{0}%"), FText::AsNumber(Display.BaseValue))
			: FText::AsNumber(Display.BaseValue);
		const FText BonusText = bPercent
			? FText::Format(NSLOCTEXT("WHItemStats", "PercentStatValue", "{0}%"), FText::AsNumber(Display.Bonus))
			: FText::AsNumber(Display.Bonus);

		const FText Format = Display.Bonus > 0
			? NSLOCTEXT(
				"WHItemTooltip",
				"PositiveBonusRichText",
				"{0} {1} <StatBonusPositive>+ {2}</>")
			: NSLOCTEXT(
				"WHItemTooltip",
				"NegativeBonusRichText",
				"{0} {1} <StatBonusNegative>{2}</>");

		Lines.Add(
			FText::Format(
				Format,
				SafeDisplayName,
				BaseText,
				BonusText));
	}

	StatsText->SetText(
		FText::Join(
			FText::FromString(TEXT("\n")),
			Lines));

	StatsText->SetVisibility(Lines.IsEmpty()
		? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

bool UWHItemTooltipWidget::SetRelic(
	UGridInventoryComponent* InInventory,
	const FWHRelicEntry& InEntry,
	bool bInEquipped)
{
	UnbindStatSources();
	RefreshDescriptionTexts(nullptr);

	ObservedInventory = nullptr;
	ObservedInstanceId = FGuid();
	RefreshSetSynergyText();
	
	// 장비 툴팁의 착용 정보가 유물에 남지 않도록 초기화.
	RefreshEquipmentInfo();

	if (SellPriceText)
	{
		SellPriceText->SetVisibility(
			ESlateVisibility::HitTestInvisible);
	}

	if (QuantityText)
	{
		QuantityText->SetVisibility(
			ESlateVisibility::HitTestInvisible);
	}

	if (StatsText)
	{
		StatsText->SetText(FText::GetEmpty());
		StatsText->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (!IsValid(InInventory)
		|| !InInventory->ItemDefinitions
		|| InEntry.DefinitionId.IsNone())
	{
		return false;
	}

	const FWHItemDefinitionRowStruct* ItemRow =
		InInventory->ItemDefinitions
			->FindRow<FWHItemDefinitionRowStruct>(
				InEntry.DefinitionId,
				TEXT("RelicTooltip"),
				false);

	if (!ItemRow)
	{
		return false;
	}

	FGridItemDefinition Definition;

	const bool bResolved = InInventory->ResolveDefinition(
		InEntry.DefinitionId,
		Definition);

	if (ItemIcon)
	{
		UTexture2D* IconTexture = bResolved
			? Definition.Icon.LoadSynchronous()
			: nullptr;

		ItemIcon->SetBrushFromTexture(IconTexture);

		ItemIcon->SetVisibility(
			IconTexture
			? ESlateVisibility::HitTestInvisible
			: ESlateVisibility::Collapsed);
	}

	if (ItemNameText)
	{
		ItemNameText->SetText(
			bResolved
			? Definition.DisplayName
			: FText::FromName(InEntry.DefinitionId));

		ItemNameText->SetColorAndOpacity(
			FSlateColor(
				WHItemRarityStyle::GetBaseColor(ItemRow->Rarity)));
	}

	if (RarityText)
	{
		RarityText->SetText(
			WHItemTooltip::GetRarityText(ItemRow->Rarity));
	}

	RefreshDescriptionTexts(ItemRow);

	if (SellPriceText)
	{
		const UWHItemPriceProjectSettings* PriceSettings =
			GetDefault<UWHItemPriceProjectSettings>();

		const UWHItemPriceRulesDataAsset* PriceRules =
			PriceSettings
			? PriceSettings->GetItemPriceRules()
			: nullptr;

		const int32 Price = PriceRules
			? PriceRules->CalculateSellPrice(*ItemRow)
			: 0;

		SellPriceText->SetText(
			Price > 0
			? FText::Format(
				FText::FromString(TEXT("판매가: {0}")),
				FText::AsNumber(Price))
			: FText::FromString(TEXT("판매 불가")));
	}

	if (QuantityText)
	{
		const FText StateText = FText::FromString(
			bInEquipped ? TEXT("착용 중") : TEXT("보관 중"));

		QuantityText->SetText(
			InEntry.RemainingActivations >= 0
			? FText::Format(
				FText::FromString(TEXT("{0} / 남은 발동: {1}")),
				StateText,
				FText::AsNumber(InEntry.RemainingActivations))
			: StateText);
	}

	return true;
}

void UWHItemTooltipWidget::RefreshSetSynergyText()
{
	if (SetNameText) { SetNameText->SetText(FText::GetEmpty()); }
	if (SetEquipmentCountText) { SetEquipmentCountText->SetText(FText::GetEmpty()); }
	if (SetMembersBox) { SetMembersBox->ClearChildren(); }
	if (SetOptionsBox) { SetOptionsBox->ClearChildren(); }
	if (SetStatusText)
	{
		SetStatusText->SetText(FText::GetEmpty());
		SetStatusText->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (SetSynergyPanel)
	{
		SetSynergyPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (!SetSynergyText)
	{
		return;
	}
	SetSynergyText->SetText(FText::GetEmpty());
	SetSynergyText->SetVisibility(ESlateVisibility::Collapsed);
	if (!IsValid(ObservedInventory) || !ObservedInstanceId.IsValid()
		|| !IsValid(ObservedInventory->ItemDefinitions))
	{
		return;
	}
	FGridInventorySlot InventorySlot;
	if (!ObservedInventory->GetSlot(ObservedInstanceId, InventorySlot) || !IsValid(InventorySlot.Item.Get()))
	{
		return;
	}
	const FWHItemDefinitionRowStruct* ItemRow = ObservedInventory->ItemDefinitions
		->FindRow<FWHItemDefinitionRowStruct>(InventorySlot.Item->GetDefinitionId(), TEXT("TooltipSet"), false);
	if (!ItemRow || ItemRow->EquipmentType == EGridEquipmentSlot::None || ItemRow->SetSynergyPoints.IsEmpty())
	{
		return;
	}
	const UDataTable* Rules = IsValid(ObservedSetSynergy) && IsValid(ObservedSetSynergy->SetSynergyTable)
		? ObservedSetSynergy->SetSynergyTable.Get() : SetSynergyTable.Get();
	if (!IsValid(Rules) || !Rules->GetRowStruct()
		|| !Rules->GetRowStruct()->IsChildOf(FWHSetSynergyRowStruct::StaticStruct()))
	{
		return;
	}
	TArray<FName> RuleIds;
	ItemRow->SetSynergyPoints.GetKeys(RuleIds);
	RuleIds.Sort([Rules](const FName& Left, const FName& Right)
	{
		const FWHSetSynergyRowStruct* LeftRule = Rules->FindRow<FWHSetSynergyRowStruct>(Left, TEXT("TooltipSetSort"), false);
		const FWHSetSynergyRowStruct* RightRule = Rules->FindRow<FWHSetSynergyRowStruct>(Right, TEXT("TooltipSetSort"), false);
		if (LeftRule && RightRule && LeftRule->RequiredPoints != RightRule->RequiredPoints)
		{
			return LeftRule->RequiredPoints < RightRule->RequiredPoints;
		}
		return Left.LexicalLess(Right);
	});
	const TArray<FWHSetSynergyStateStruct> States = IsValid(ObservedSetSynergy)
		? ObservedSetSynergy->GetSetSynergyStates() : TArray<FWHSetSynergyStateStruct>();
	TArray<FString> Lines;
	for (const FName RuleId : RuleIds)
	{
		if (ItemRow->SetSynergyPoints.FindRef(RuleId) <= 0)
		{
			continue;
		}
		const FWHSetSynergyRowStruct* Rule = Rules->FindRow<FWHSetSynergyRowStruct>(RuleId, TEXT("TooltipSetRule"), false);
		if (!Rule)
		{
			continue;
		}
		const FWHSetSynergyStateStruct* State = States.FindByPredicate(
			[RuleId](const FWHSetSynergyStateStruct& Candidate) { return Candidate.SynergyId == RuleId; });
		const bool bActive = State && State->bActive;
		FString Line = WHItemTooltip::EscapeRichText(Rule->DisplayName.IsEmpty()
			? RuleId.ToString() : Rule->DisplayName.ToString());
		// 실제 서버 적용 결과로만 활성 표시. 기준 충족만으로 활성으로 오인하지 않습니다.
		Line += bActive ? TEXT("  [활성]") : TEXT("  [미활성]");
		if (State && IsValid(ObservedSetSynergy) && ObservedSetSynergy->bShowSetSynergyPoints)
		{
			Line += FString::Printf(TEXT(" [%d/%d]"), State->Points, State->RequiredPoints);
		}
		if (!Rule->Description.IsEmptyOrWhitespace())
		{
			Line += TEXT("\n") + WHItemTooltip::EscapeRichText(Rule->Description.ToString());
		}
		Lines.Add(bActive ? TEXT("<StatBonusPositive>") + Line + TEXT("</>") : Line);
	}
	if (Lines.IsEmpty())
	{
		return;
	}
	if (!IsValid(ObservedSetSynergy) || !ObservedSetSynergy->bEnableSetSynergy)
	{
		Lines.Add(TEXT("세트 효과 사용이 꺼져 있습니다."));
	}
	SetSynergyText->SetText(FText::FromString(FString::Join(Lines, TEXT("\n\n"))));
	const bool bHasReferenceLayout = SetNameText && SetEquipmentCountText && SetMembersBox && SetOptionsBox;
	SetSynergyText->SetVisibility(bHasReferenceLayout
		? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	if (bHasReferenceLayout && WidgetTree)
	{
		// Use the same data as the existing set component. This is presentation only.
		const FLinearColor Gold(0.83f, 0.64f, 0.28f, 1.f);
		const FLinearColor Muted(0.46f, 0.49f, 0.55f, 1.f);
		const FLinearColor White(0.88f, 0.89f, 0.92f, 1.f);
		const FSlateFontInfo BodyFont = SetEquipmentCountText->GetFont();
		const auto MakeText = [this, &BodyFont](const FText& Content, const FLinearColor& Color)
		{
			UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>();
			Text->SetText(Content);
			Text->SetFont(BodyFont);
			Text->SetColorAndOpacity(FSlateColor(Color));
			Text->SetAutoWrapText(true);
			Text->SetVisibility(ESlateVisibility::HitTestInvisible);
			return Text;
		};
		const auto MatchesSet = [&RuleIds](const FWHItemDefinitionRowStruct* Candidate)
		{
			return Candidate && Candidate->EquipmentType != EGridEquipmentSlot::None
				&& RuleIds.ContainsByPredicate([Candidate](FName RuleId)
				{
					return Candidate->SetSynergyPoints.FindRef(RuleId) > 0;
				});
		};
		TArray<FName> Members;
		for (FName CandidateId : ObservedInventory->ItemDefinitions->GetRowNames())
		{
			if (MatchesSet(ObservedInventory->ItemDefinitions->FindRow<FWHItemDefinitionRowStruct>(
				CandidateId, TEXT("TooltipSetMember"), false)))
			{
				Members.Add(CandidateId);
			}
		}
		Members.Sort([this](FName Left, FName Right)
		{
			const auto* LeftRow = ObservedInventory->ItemDefinitions->FindRow<FWHItemDefinitionRowStruct>(Left, TEXT("TooltipMemberSort"), false);
			const auto* RightRow = ObservedInventory->ItemDefinitions->FindRow<FWHItemDefinitionRowStruct>(Right, TEXT("TooltipMemberSort"), false);
			if (LeftRow->EquipmentType != RightRow->EquipmentType)
			{
				return static_cast<uint8>(LeftRow->EquipmentType) < static_cast<uint8>(RightRow->EquipmentType);
			}
			return Left.LexicalLess(Right);
		});
		TSet<FName> EquippedMembers;
		for (const FGridInventorySlot& Entry : ObservedInventory->GetSlotsView())
		{
			if (IsValid(Entry.Item.Get()) && Entry.EquippedSlot != EGridEquipmentSlot::None
				&& Members.Contains(Entry.Item->GetDefinitionId()))
			{
				EquippedMembers.Add(Entry.Item->GetDefinitionId());
			}
		}
		for (const FName MemberId : Members)
		{
			const auto* Member = ObservedInventory->ItemDefinitions->FindRow<FWHItemDefinitionRowStruct>(MemberId, TEXT("TooltipMember"), false);
			const bool bEquipped = EquippedMembers.Contains(MemberId);
			UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
			SetMembersBox->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 5));
			USizeBox* CheckSize = WidgetTree->ConstructWidget<USizeBox>();
			CheckSize->SetWidthOverride(19.f);
			CheckSize->SetHeightOverride(19.f);
			Row->AddChildToHorizontalBox(CheckSize)->SetVerticalAlignment(VAlign_Center);
			UBorder* Check = WidgetTree->ConstructWidget<UBorder>();
			CheckSize->AddChild(Check);
			Check->SetPadding(FMargin(1));
			Check->SetHorizontalAlignment(HAlign_Center);
			Check->SetVerticalAlignment(VAlign_Center);
			Check->SetBrush(FSlateRoundedBoxBrush(bEquipped ? Gold : FLinearColor(0.035f, 0.04f, 0.05f, 1.f),
				2.f, bEquipped ? Gold : Muted, 1.f));
			Check->AddChild(MakeText(bEquipped ? FText::FromString(TEXT("✓")) : FText::GetEmpty(), FLinearColor(0.025f, 0.03f, 0.04f, 1.f)));
			UTextBlock* Name = MakeText(Member->DisplayName, bEquipped ? Gold : Muted);
			UHorizontalBoxSlot* NameSlot = Row->AddChildToHorizontalBox(Name);
			NameSlot->SetPadding(FMargin(9, 0, 0, 0));
			NameSlot->SetVerticalAlignment(VAlign_Center);
			NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}
		FString SetName;
		for (const FName RuleId : RuleIds)
		{
			const auto* Rule = Rules->FindRow<FWHSetSynergyRowStruct>(RuleId, TEXT("TooltipOptionCard"), false);
			if (!Rule || ItemRow->SetSynergyPoints.FindRef(RuleId) <= 0) { continue; }
			if (SetName.IsEmpty())
			{
				SetName = Rule->DisplayName.IsEmpty() ? RuleId.ToString() : Rule->DisplayName.ToString();
				SetName.RemoveFromEnd(FString::Printf(TEXT(" (%d개)"), Rule->RequiredPoints));
			}
			const auto* State = States.FindByPredicate([RuleId](const FWHSetSynergyStateStruct& Candidate)
			{
				return Candidate.SynergyId == RuleId;
			});
			// Matching equipped pieces do not prove that the gameplay effect applied.
			const bool bActive = IsValid(ObservedSetSynergy) && ObservedSetSynergy->bEnableSetSynergy && State && State->bActive;
			UBorder* Card = WidgetTree->ConstructWidget<UBorder>();
			Card->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.028f, 0.032f, 0.044f, 0.96f),
				3.f, bActive ? Gold.CopyWithNewOpacity(0.65f) : Muted.CopyWithNewOpacity(0.5f), 1.f));
			Card->SetPadding(FMargin(10, 8));
			SetOptionsBox->AddChildToVerticalBox(Card)->SetPadding(FMargin(0, 0, 0, 8));
			UVerticalBox* CardContent = WidgetTree->ConstructWidget<UVerticalBox>();
			Card->AddChild(CardContent);
			UHorizontalBox* CardHeader = WidgetTree->ConstructWidget<UHorizontalBox>();
			CardContent->AddChildToVerticalBox(CardHeader)->SetPadding(FMargin(0, 0, 0, 5));
			UTextBlock* Threshold = MakeText(FText::Format(NSLOCTEXT("WHItemTooltip", "SetPieceThreshold", "{0}개 착용"), FText::AsNumber(Rule->RequiredPoints)), bActive ? Gold : Muted);
			CardHeader->AddChildToHorizontalBox(Threshold)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			UBorder* Badge = WidgetTree->ConstructWidget<UBorder>();
			Badge->SetBrush(FSlateRoundedBoxBrush(FLinearColor::Transparent, 2.f, bActive ? Gold : Muted, 1.f));
			Badge->SetPadding(FMargin(5, 2));
			UTextBlock* BadgeText = MakeText(bActive ? NSLOCTEXT("WHItemTooltip", "SetActive", "활성") : NSLOCTEXT("WHItemTooltip", "SetInactive", "미활성"), bActive ? Gold : Muted);
			FSlateFontInfo BadgeFont = BodyFont;
			BadgeFont.Size = FMath::Max(10, BodyFont.Size - 2);
			BadgeText->SetFont(BadgeFont);
			Badge->AddChild(BadgeText);
			CardHeader->AddChildToHorizontalBox(Badge);
			CardContent->AddChildToVerticalBox(MakeText(Rule->Description, bActive ? White : Muted));
		}
		SetNameText->SetText(FText::FromString(SetName));
		SetEquipmentCountText->SetText(FText::Format(NSLOCTEXT("WHItemTooltip", "SetEquippedPieces", "착용 {0} / {1}"),
			FText::AsNumber(EquippedMembers.Num()), FText::AsNumber(Members.Num())));
		if (SetStatusText && (!IsValid(ObservedSetSynergy) || !ObservedSetSynergy->bEnableSetSynergy))
		{
			SetStatusText->SetText(NSLOCTEXT("WHItemTooltip", "SetDisabledNote", "세트 효과 사용이 꺼져 있습니다."));
			SetStatusText->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
	}
	if (SetSynergyPanel)
	{
		SetSynergyPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}

void UWHItemTooltipWidget::RefreshDescriptionTexts(const FWHItemDefinitionRowStruct* ItemRow)
{
	const auto SetOptionalText = [](UTextBlock* TextWidget, const FText& Text)
	{
		if (TextWidget)
		{
			TextWidget->SetText(Text);
			TextWidget->SetVisibility(Text.IsEmptyOrWhitespace()
				? ESlateVisibility::Collapsed
				: ESlateVisibility::HitTestInvisible);
		}
	};

	const bool bEquipment = ItemRow && ItemRow->EquipmentType != EGridEquipmentSlot::None;
	const FText EmptyText = FText::GetEmpty();
	SetOptionalText(DescriptionText, ItemRow ? ItemRow->Description : EmptyText);
	SetOptionalText(FlavorText, ItemRow ? ItemRow->FlavorText : EmptyText);
	SetOptionalText(EffectDescriptionText,
		ItemRow && !bEquipment ? ItemRow->EffectDescription : EmptyText);

	if (WHDescriptionHeading)
	{
		WHDescriptionHeading->SetVisibility(bEquipment && !ItemRow->Description.IsEmptyOrWhitespace()
			? ESlateVisibility::HitTestInvisible
			: ESlateVisibility::Collapsed);
	}
}

void UWHItemTooltipWidget::RefreshEquipmentInfo()
{
	// 다른 아이템의 정보가 남지 않도록 먼저 초기화합니다.
	if (EquipmentSlotText)
	{
		EquipmentSlotText->SetText(FText::GetEmpty());
		EquipmentSlotText->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (EquippedStateText)
	{
		EquippedStateText->SetText(FText::GetEmpty());
		EquippedStateText->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (!IsValid(ObservedInventory)
		|| !ObservedInstanceId.IsValid()
		|| !ObservedInventory->ItemDefinitions)
	{
		return;
	}

	FGridInventorySlot InventorySlot;

	if (!ObservedInventory->GetSlot(ObservedInstanceId, InventorySlot)
	|| !IsValid(InventorySlot.Item.Get()))
	{
		return;
	}

	const FWHItemDefinitionRowStruct* ItemRow =
		ObservedInventory->ItemDefinitions
			->FindRow<FWHItemDefinitionRowStruct>(
			InventorySlot.Item->GetDefinitionId(),
				TEXT("TooltipEquipmentInfo"),
				false);

	if (!ItemRow)
	{
		return;
	}

	const bool bEquipment =
		ItemRow->EquipmentType != EGridEquipmentSlot::None;

	// 장비에서는 숨기고, 다른 종류에서는 기존 표시를 유지합니다.
	if (SellPriceText)
	{
		SellPriceText->SetVisibility(
			bEquipment
				? ESlateVisibility::Collapsed
				: ESlateVisibility::HitTestInvisible);
	}

	if (QuantityText)
	{
		QuantityText->SetVisibility(
			bEquipment
				? ESlateVisibility::Collapsed
				: ESlateVisibility::HitTestInvisible);
	}

	if (!bEquipment)
	{
		return;
	}

	FText SlotName;

	switch (ItemRow->EquipmentType)
	{
	case EGridEquipmentSlot::Head:
		SlotName = FText::FromString(TEXT("머리"));
		break;

	case EGridEquipmentSlot::Body:
		SlotName = FText::FromString(TEXT("의복"));
		break;

	case EGridEquipmentSlot::Weapon:
		SlotName = FText::FromString(TEXT("무기"));
		break;

	case EGridEquipmentSlot::Hands:
		SlotName = FText::FromString(TEXT("장갑"));
		break;

	case EGridEquipmentSlot::Feet:
		SlotName = FText::FromString(TEXT("신발"));
		break;

	case EGridEquipmentSlot::Accessory:
		SlotName = FText::FromString(TEXT("장신구"));
		break;

	case EGridEquipmentSlot::Legs:
		SlotName = FText::FromString(TEXT("하의"));
		break;

	case EGridEquipmentSlot::Arms:
		SlotName = FText::FromString(TEXT("팔"));
		break;

	case EGridEquipmentSlot::Waist:
		SlotName = FText::FromString(TEXT("허리"));
		break;

	case EGridEquipmentSlot::Shoulders:
		SlotName = FText::FromString(TEXT("어깨"));
		break;

	case EGridEquipmentSlot::Wrists:
		SlotName = FText::FromString(TEXT("손목"));
		break;

	case EGridEquipmentSlot::Ring:
		SlotName = FText::FromString(TEXT("반지"));
		break;

	case EGridEquipmentSlot::Neck:
		SlotName = FText::FromString(TEXT("목걸이"));
		break;

	default:
		SlotName = FText::FromString(TEXT("장비"));
		break;
	}

	if (EquipmentSlotText)
	{
		EquipmentSlotText->SetText(SlotName);
		EquipmentSlotText->SetVisibility(
			ESlateVisibility::HitTestInvisible);
	}

	// 보유 여부가 아니라 실제 장착 슬롯을 확인합니다.
	const bool bEquipped =
		InventorySlot.EquippedSlot != EGridEquipmentSlot::None;

	if (EquippedStateText && bEquipped)
	{
		EquippedStateText->SetText(
			FText::FromString(TEXT("착용 중")));

		EquippedStateText->SetVisibility(
			ESlateVisibility::HitTestInvisible);
	}
}
