#include "WHCharacterInfoWidget.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WrapBox.h"
#include "Engine/DataTable.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/AbilitySystem/Component/WHAugmentTypes.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Characters/WHHeroData.h"
#include "WH/Core/WHGameState.h"
#include "WH/Core/WHPlayerState.h"
#include "WH/Item/Components/WHRelicComponent.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"
#include "WH/Record/WHRecordSettings.h"
#include "WH/Record/WHRunRecordComponent.h"
#include "WH/UI/Core/WHUIManagerSubsystem.h"
#include "WH/UI/Core/WHUISettings.h"

#define LOCTEXT_NAMESPACE "WHCharacterInfo"

namespace
{
	const UDataTable* LoadInfoTable(const TSoftObjectPtr<UDataTable>& Table)
	{
		return Table.IsNull() ? nullptr : Table.LoadSynchronous();
	}

	FText FindInfoAugmentName(FName NodeId)
	{
		for (const TSoftObjectPtr<UDataTable>& AugmentTable : GetDefault<UWHRecordSettings>()->AugmentTables)
		{
			const UDataTable* Table = LoadInfoTable(AugmentTable);
			const FWHAugmentNodeRow* Row = Table ? Table->FindRow<FWHAugmentNodeRow>(NodeId, TEXT("WHCharacterInfo"), false) : nullptr;
			if (Row && !Row->DisplayName.IsEmpty())
			{
				return Row->DisplayName;
			}
		}
		return FText::FromName(NodeId);
	}

	FText FormatInfoSeconds(int64 Seconds)
	{
		Seconds = FMath::Max<int64>(Seconds, 0);
		return FText::FromString(FString::Printf(TEXT("%lld:%02lld"), Seconds / 60, Seconds % 60));
	}

	/** 0.255 → 25.5% (비율 속성: 치명타 확률·피해, 쿨타임 감소, 피해 감소, 공격 속도 배율) */
	FText FormatPercent(float Ratio)
	{
		FNumberFormattingOptions Options;
		Options.MaximumFractionalDigits = 1;
		return FText::AsPercent(Ratio, &Options);
	}

	FText FormatWhole(float Value)
	{
		return FText::AsNumber(FMath::RoundToInt(Value));
	}

	/** 능력치 창이 보여 주는 속성 (바뀌면 다시 쓴다) */
	TArray<FGameplayAttribute> GetShownAttributes()
	{
		return {
			UWHCharacterAttributeSet::GetHealthAttribute(),
			UWHCharacterAttributeSet::GetMaxHealthAttribute(),
			UWHCharacterAttributeSet::GetAttackPowerAttribute(),
			UWHCharacterAttributeSet::GetDefenseAttribute(),
			UWHCharacterAttributeSet::GetAttackSpeedAttribute(),
			UWHCharacterAttributeSet::GetCriticalChanceAttribute(),
			UWHCharacterAttributeSet::GetCriticalDamageAttribute(),
			UWHCharacterAttributeSet::GetSkillCooldownReductionPercentAttribute(),
			UWHCharacterAttributeSet::GetDamageReductionAttribute(),
			UWHCharacterAttributeSet::GetMoveSpeedAttribute() };
	}
}

void UWHCharacterInfoWidget::Toggle(APlayerController* PC)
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
	UIManager->PushWidget(EWHUILayerType::Menu, StaticClass(), /*bBlockGameInput*/ true);
}

const FWHCharacterInfoSettingsStruct& UWHCharacterInfoWidget::GetSettings() const
{
	return GetDefault<UWHUISettings>()->CharacterInfo;
}

void UWHCharacterInfoWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true);
	BuildLayout();
}

void UWHCharacterInfoWidget::NativeConstruct()
{
	Super::NativeConstruct();
	RefreshCharacter();
	RefreshRun();
}

void UWHCharacterInfoWidget::NativeDestruct()
{
	if (UAbilitySystemComponent* ASC = BoundASC.Get())
	{
		for (const TPair<FGameplayAttribute, FDelegateHandle>& Handle : AttributeHandles)
		{
			ASC->GetGameplayAttributeValueChangeDelegate(Handle.Key).Remove(Handle.Value);
		}
	}
	AttributeHandles.Reset();
	BoundASC.Reset();
	Super::NativeDestruct();
}

FReply UWHCharacterInfoWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		Close();
		return FReply::Handled();
	}

	// 창이 떠 있으면 게임 입력이 막혀 여는 입력이 안 오니 같은 키를 여기서 받아 닫는다
	const UEnhancedInputLocalPlayerSubsystem* InputSubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetOwningLocalPlayer());
	const UInputAction* Action = GetSettings().ToggleAction.LoadSynchronous();
	if (!InKeyEvent.IsRepeat() && InputSubsystem && Action && InputSubsystem->QueryKeysMappedToAction(Action).Contains(InKeyEvent.GetKey()))
	{
		Close();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UWHCharacterInfoWidget::Close()
{
	if (UWHUIManagerSubsystem* UIManager = ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(GetOwningLocalPlayer()))
	{
		UIManager->PopWidget(this);
	}
	else
	{
		RemoveFromParent();
	}
}

UTextBlock* UWHCharacterInfoWidget::MakeText(const FSlateFontInfo& Font, const FLinearColor& Color)
{
	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>();
	Text->SetFont(Font);
	Text->SetColorAndOpacity(FSlateColor(Color));
	return Text;
}

void UWHCharacterInfoWidget::BuildLayout()
{
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return;
	}
	const FWHCharacterInfoSettingsStruct& Settings = GetSettings();

	// 화면 가운데 금테 창 하나, 안에 두 열
	UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>();
	WidgetTree->RootWidget = Root;

	UBorder* Frame = WidgetTree->ConstructWidget<UBorder>();
	Frame->SetBrush(FSlateRoundedBoxBrush(Settings.PanelColor, 4.f, Settings.GoldColor, 1.f));
	Frame->SetPadding(FMargin(36.f, 30.f));
	if (UOverlaySlot* FrameSlot = Root->AddChildToOverlay(Frame))
	{
		FrameSlot->SetHorizontalAlignment(HAlign_Center);
		FrameSlot->SetVerticalAlignment(VAlign_Center);
	}
	UHorizontalBox* Columns = WidgetTree->ConstructWidget<UHorizontalBox>();
	Frame->SetContent(Columns);

	// --- 왼쪽: 직업 + 능력치 ---
	USizeBox* LeftSize = WidgetTree->ConstructWidget<USizeBox>();
	LeftSize->SetWidthOverride(Settings.ColumnWidth);
	Columns->AddChildToHorizontalBox(LeftSize);
	UVerticalBox* Left = WidgetTree->ConstructWidget<UVerticalBox>();
	LeftSize->SetContent(Left);

	UHorizontalBox* JobRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	Left->AddChildToVerticalBox(JobRow);
	USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>();
	IconSize->SetWidthOverride(Settings.JobIconSize);
	IconSize->SetHeightOverride(Settings.JobIconSize);
	JobIcon = WidgetTree->ConstructWidget<UImage>();
	IconSize->SetContent(JobIcon);
	if (UHorizontalBoxSlot* IconSlot = JobRow->AddChildToHorizontalBox(IconSize))
	{
		IconSlot->SetVerticalAlignment(VAlign_Center);
		IconSlot->SetPadding(FMargin(0.f, 0.f, 12.f, 0.f));
	}
	JobText = MakeText(Settings.TitleFont, Settings.TextColor);
	if (UHorizontalBoxSlot* JobSlot = JobRow->AddChildToHorizontalBox(JobText))
	{
		JobSlot->SetVerticalAlignment(VAlign_Center);
	}

	UVerticalBox* StatList = WidgetTree->ConstructWidget<UVerticalBox>();
	AddSection(Left, LOCTEXT("Stats", "능력치"))->AddChild(StatList);
	HealthText = AddStatRow(StatList, LOCTEXT("Health", "체력"));
	AttackPowerText = AddStatRow(StatList, LOCTEXT("AttackPower", "공격력"));
	DefenseText = AddStatRow(StatList, LOCTEXT("Defense", "방어력"));
	AttackSpeedText = AddStatRow(StatList, LOCTEXT("AttackSpeed", "공격 속도"));
	CriticalChanceText = AddStatRow(StatList, LOCTEXT("CriticalChance", "치명타 확률"));
	CriticalDamageText = AddStatRow(StatList, LOCTEXT("CriticalDamage", "치명타 피해"));
	CooldownReductionText = AddStatRow(StatList, LOCTEXT("CooldownReduction", "쿨타임 감소"));
	DamageReductionText = AddStatRow(StatList, LOCTEXT("DamageReduction", "받는 피해 감소"));
	MoveSpeedText = AddStatRow(StatList, LOCTEXT("MoveSpeed", "이동 속도"));

	// --- 오른쪽: 이번 등반 ---
	USizeBox* RightSize = WidgetTree->ConstructWidget<USizeBox>();
	RightSize->SetWidthOverride(Settings.ColumnWidth);
	if (UHorizontalBoxSlot* RightSlot = Columns->AddChildToHorizontalBox(RightSize))
	{
		RightSlot->SetPadding(FMargin(Settings.ColumnGap, 0.f, 0.f, 0.f));
	}
	RunColumn = RightSize;
	UVerticalBox* Right = WidgetTree->ConstructWidget<UVerticalBox>();
	RightSize->SetContent(Right);

	UTextBlock* RunTitle = MakeText(Settings.TitleFont, Settings.TextColor);
	RunTitle->SetText(LOCTEXT("RunTitle", "이번 등반"));
	Right->AddChildToVerticalBox(RunTitle);

	// 진행 시간 / 처치 / 입힌 피해
	UUniformGridPanel* StatGrid = WidgetTree->ConstructWidget<UUniformGridPanel>();
	StatGrid->SetSlotPadding(FMargin(0.f, 0.f, 12.f, 0.f));
	if (UVerticalBoxSlot* GridSlot = Right->AddChildToVerticalBox(StatGrid))
	{
		GridSlot->SetHorizontalAlignment(HAlign_Fill);
		GridSlot->SetPadding(FMargin(0.f, 24.f, 0.f, 0.f));
	}
	const FText StatNames[] = { LOCTEXT("PlayTime", "진행 시간"), LOCTEXT("Kills", "처치"), LOCTEXT("Damage", "입힌 피해") };
	TObjectPtr<UTextBlock>* StatValues[] = { &PlayTimeText, &KillsText, &DamageText };
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(StatNames); ++Index)
	{
		UVerticalBox* Cell = WidgetTree->ConstructWidget<UVerticalBox>();
		UTextBlock* Name = MakeText(Settings.SmallFont, Settings.TextSubColor);
		Name->SetText(StatNames[Index]);
		if (UVerticalBoxSlot* NameSlot = Cell->AddChildToVerticalBox(Name))
		{
			NameSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
		}
		*StatValues[Index] = MakeText(Settings.NumberFont, Settings.TextColor);
		Cell->AddChildToVerticalBox(*StatValues[Index]);
		if (UUniformGridSlot* CellSlot = StatGrid->AddChildToUniformGrid(Cell, 0, Index))
		{
			CellSlot->SetHorizontalAlignment(HAlign_Fill);
		}
	}

	AugmentList = WidgetTree->ConstructWidget<UVerticalBox>();
	AddSection(Right, FText::GetEmpty(), &AugmentLabel)->AddChild(AugmentList);

	RelicList = WidgetTree->ConstructWidget<UWrapBox>();
	RelicList->SetInnerSlotPadding(FVector2D(3.f, 3.f));
	AddSection(Right, FText::GetEmpty(), &RelicLabel)->AddChild(RelicList);
}

UPanelWidget* UWHCharacterInfoWidget::AddSection(UVerticalBox* Column, const FText& Label, TObjectPtr<UTextBlock>* OutLabel)
{
	const FWHCharacterInfoSettingsStruct& Settings = GetSettings();
	UVerticalBox* Section = WidgetTree->ConstructWidget<UVerticalBox>();
	if (UVerticalBoxSlot* SectionSlot = Column->AddChildToVerticalBox(Section))
	{
		SectionSlot->SetHorizontalAlignment(HAlign_Fill);
		SectionSlot->SetPadding(FMargin(0.f, 24.f, 0.f, 0.f));
	}

	UTextBlock* LabelText = MakeText(Settings.LabelFont, Settings.AccentColor);
	LabelText->SetText(Label);
	if (UVerticalBoxSlot* LabelSlot = Section->AddChildToVerticalBox(LabelText))
	{
		LabelSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
	}
	if (OutLabel)
	{
		*OutLabel = LabelText;
	}
	return Section;
}

UTextBlock* UWHCharacterInfoWidget::AddStatRow(UVerticalBox* List, const FText& Name)
{
	const FWHCharacterInfoSettingsStruct& Settings = GetSettings();

	// 이름은 왼쪽, 값은 오른쪽 끝
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTextBlock* NameText = MakeText(Settings.BodyFont, Settings.TextSubColor);
	NameText->SetText(Name);
	if (UHorizontalBoxSlot* NameSlot = Row->AddChildToHorizontalBox(NameText))
	{
		NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		NameSlot->SetVerticalAlignment(VAlign_Center);
	}
	UTextBlock* ValueText = MakeText(Settings.StatValueFont, Settings.TextColor);
	if (UHorizontalBoxSlot* ValueSlot = Row->AddChildToHorizontalBox(ValueText))
	{
		ValueSlot->SetVerticalAlignment(VAlign_Center);
	}
	if (UVerticalBoxSlot* RowSlot = List->AddChildToVerticalBox(Row))
	{
		RowSlot->SetHorizontalAlignment(HAlign_Fill);
		RowSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
	}
	return ValueText;
}

void UWHCharacterInfoWidget::RefreshCharacter()
{
	const APlayerController* PC = GetOwningPlayer();
	const AWHCharacter* Character = PC ? Cast<AWHCharacter>(PC->GetPawn()) : nullptr;
	const UWHHeroData* Hero = Character ? Character->GetHeroData() : nullptr;
	JobText->SetText(Hero ? Hero->DisplayName : FText::GetEmpty());
	UTexture2D* Icon = Hero && !Hero->Icon.IsNull() ? Hero->Icon.LoadSynchronous() : nullptr;
	if (Icon)
	{
		JobIcon->SetBrushFromTexture(Icon);
	}
	JobIcon->GetParent()->SetVisibility(Icon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);

	// 능력치: 열려 있는 동안 값이 바뀌면 다시 쓴다
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(PC ? PC->GetPawn() : nullptr);
	if (ASC && ASC != BoundASC.Get())
	{
		BoundASC = ASC;
		for (const FGameplayAttribute& Attribute : GetShownAttributes())
		{
			AttributeHandles.Emplace(Attribute, ASC->GetGameplayAttributeValueChangeDelegate(Attribute).AddUObject(this, &ThisClass::HandleAttributeChanged));
		}
	}
	RefreshStats();
}

void UWHCharacterInfoWidget::HandleAttributeChanged(const FOnAttributeChangeData& Data)
{
	RefreshStats();
}

void UWHCharacterInfoWidget::RefreshStats()
{
	const UAbilitySystemComponent* ASC = BoundASC.Get();
	auto Get = [ASC](const FGameplayAttribute& Attribute)
	{
		return ASC ? ASC->GetNumericAttribute(Attribute) : 0.f;
	};
	HealthText->SetText(FText::Format(LOCTEXT("HealthValue", "{0} / {1}"),
		FormatWhole(Get(UWHCharacterAttributeSet::GetHealthAttribute())), FormatWhole(Get(UWHCharacterAttributeSet::GetMaxHealthAttribute()))));
	AttackPowerText->SetText(FormatWhole(Get(UWHCharacterAttributeSet::GetAttackPowerAttribute())));
	DefenseText->SetText(FormatWhole(Get(UWHCharacterAttributeSet::GetDefenseAttribute())));
	AttackSpeedText->SetText(FormatPercent(Get(UWHCharacterAttributeSet::GetAttackSpeedAttribute())));
	CriticalChanceText->SetText(FormatPercent(Get(UWHCharacterAttributeSet::GetCriticalChanceAttribute())));
	CriticalDamageText->SetText(FormatPercent(Get(UWHCharacterAttributeSet::GetCriticalDamageAttribute())));
	CooldownReductionText->SetText(FormatPercent(Get(UWHCharacterAttributeSet::GetSkillCooldownReductionPercentAttribute())));
	DamageReductionText->SetText(FormatPercent(Get(UWHCharacterAttributeSet::GetDamageReductionAttribute())));
	MoveSpeedText->SetText(FormatWhole(Get(UWHCharacterAttributeSet::GetMoveSpeedAttribute())));
}

void UWHCharacterInfoWidget::RefreshRun()
{
	const FWHCharacterInfoSettingsStruct& Settings = GetSettings();
	const APlayerController* PC = GetOwningPlayer();
	const AWHGameState* GS = PC && PC->GetWorld() ? PC->GetWorld()->GetGameState<AWHGameState>() : nullptr;
	const AWHPlayerState* PS = PC ? PC->GetPlayerState<AWHPlayerState>() : nullptr;

	// 런 밖(허브·튜토리얼)은 층이 0
	const bool bInRun = GS && PS && GS->GetCurrentFloor() > 0;
	RunColumn->SetVisibility(bInRun ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (!bInRun)
	{
		return;
	}

	// 탐험 시간 통계는 층이 바뀔 때만 갱신되니, 서버(솔로)면 판 시작 시각에서 바로 센다
	const UWHRunRecordComponent* RunRecord = GS->GetRunRecordComponent();
	const int64 LiveSeconds = GS->HasAuthority() && RunRecord ? RunRecord->GetPlaySeconds() : -1;
	PlayTimeText->SetText(FormatInfoSeconds(LiveSeconds >= 0 ? LiveSeconds : PS->GetStat(EWHStatType::PlaySeconds)));
	KillsText->SetText(FText::AsNumber(PS->GetStat(EWHStatType::MonstersKilled)));
	DamageText->SetText(FText::AsNumber(PS->GetStat(EWHStatType::DamageDealt)));

	// 고른 증강 (시작 원소 노드 제외 — 결과 화면과 같은 목록)
	FWHPlayerRunResultStruct Run;
	PS->FillRunResult(Run);
	AugmentList->ClearChildren();
	for (const FName& NodeId : Run.ChosenAugments)
	{
		UTextBlock* Name = MakeText(Settings.BodyFont, Settings.TextColor);
		Name->SetText(FindInfoAugmentName(NodeId));
		if (UVerticalBoxSlot* NameSlot = AugmentList->AddChildToVerticalBox(Name))
		{
			NameSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f));
		}
	}
	if (Run.ChosenAugments.IsEmpty())
	{
		UTextBlock* None = MakeText(Settings.BodyFont, Settings.TextSubColor);
		None->SetText(LOCTEXT("NoAugment", "아직 없음"));
		AugmentList->AddChildToVerticalBox(None);
	}
	AugmentLabel->SetText(FText::Format(LOCTEXT("Augments", "얻은 증강 · {0}"), Run.ChosenAugments.Num()));

	// 유물: 등급색 테두리 칸 안에 아이콘
	const UWHRelicComponent* Relics = PS->FindComponentByClass<UWHRelicComponent>();
	const TArray<FWHRelicEntry> Entries = Relics ? Relics->GetRelics() : TArray<FWHRelicEntry>();
	const UDataTable* ItemTable = LoadInfoTable(GetDefault<UWHRecordSettings>()->ItemTable);
	RelicList->ClearChildren();
	for (const FWHRelicEntry& Entry : Entries)
	{
		const FWHItemDefinitionRowStruct* Row = ItemTable ? ItemTable->FindRow<FWHItemDefinitionRowStruct>(Entry.DefinitionId, TEXT("WHCharacterInfo"), false) : nullptr;
		const EWHItemRarityType Rarity = Row ? Row->Rarity : EWHItemRarityType::Common;
		const FLinearColor* RarityColor = Settings.RarityColors.Find(Rarity);
		const FLinearColor Outline = RarityColor ? *RarityColor : FLinearColor::White;

		USizeBox* Cell = WidgetTree->ConstructWidget<USizeBox>();
		Cell->SetWidthOverride(Settings.RelicSlotSize);
		Cell->SetHeightOverride(Settings.RelicSlotSize);
		UBorder* Frame = WidgetTree->ConstructWidget<UBorder>();
		Frame->SetBrush(FSlateRoundedBoxBrush(Settings.RelicSlotColor, 0.f, Outline, 1.f));
		Frame->SetPadding(FMargin(4.f));
		Cell->SetContent(Frame);
		if (Row && !Row->Icon.IsNull())
		{
			UImage* Icon = WidgetTree->ConstructWidget<UImage>();
			Icon->SetBrushFromTexture(Row->Icon.LoadSynchronous());
			Frame->SetContent(Icon);
		}
		if (Row)
		{
			Cell->SetToolTipText(Row->DisplayName);
		}
		RelicList->AddChildToWrapBox(Cell);
	}
	if (Entries.IsEmpty())
	{
		UTextBlock* None = MakeText(Settings.BodyFont, Settings.TextSubColor);
		None->SetText(LOCTEXT("NoRelic", "아직 없음"));
		RelicList->AddChildToWrapBox(None);
	}
	RelicLabel->SetText(FText::Format(LOCTEXT("Relics", "유물 · {0}"), Entries.Num()));
}

#undef LOCTEXT_NAMESPACE
