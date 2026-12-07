#include "WHRecordArchiveViewModel.h"
#include "WHArchiveEntryViewModels.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformApplicationMisc.h"
#include "WH/AbilitySystem/Component/WHAugmentTypes.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"
#include "WH/Monster/WHMonsterDefinitionRowStruct.h"
#include "WH/Record/WHRecordSettings.h"
#include "WH/Record/WHRecordSubsystem.h"
#include "WH/UI/Core/WHUISettings.h"

#define LOCTEXT_NAMESPACE "WHRecordArchive"

namespace
{
	const FWHRecordArchiveSettingsStruct& ArcSettings()
	{
		return GetDefault<UWHUISettings>()->RecordArchive;
	}

	ESlateVisibility ArcShowIf(bool bShow)
	{
		return bShow ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
	}

	const UDataTable* ArcLoadTable(const TSoftObjectPtr<UDataTable>& Table)
	{
		return Table.IsNull() ? nullptr : Table.LoadSynchronous();
	}

	FText ArcRoman(int32 Tier)
	{
		static const TCHAR* Numerals[] = { TEXT(""), TEXT("I"), TEXT("II"), TEXT("III"), TEXT("IV"), TEXT("V") };
		return FText::FromString(Tier >= 1 && Tier <= 5 ? Numerals[Tier] : *FString::FromInt(Tier));
	}

	FText ArcDash()
	{
		return FText::FromString(TEXT("—"));
	}

	FText ArcNumber(int64 Value)
	{
		return FText::AsNumber(Value);
	}

	FText ArcDate(const FDateTime& Date)
	{
		return FText::FromString(Date.ToString(TEXT("%Y.%m.%d")));
	}

	/** 41:08 / 1:02:33 */
	FText ArcDuration(int64 Seconds)
	{
		const int64 H = Seconds / 3600;
		const int64 M = (Seconds / 60) % 60;
		const int64 S = Seconds % 60;
		return FText::FromString(H > 0
			? FString::Printf(TEXT("%lld:%02lld:%02lld"), H, M, S)
			: FString::Printf(TEXT("%lld:%02lld"), M, S));
	}

	FText ArcPercent(double Ratio)
	{
		return FText::Format(LOCTEXT("PercentFormat", "{0}%"), FMath::RoundToInt(Ratio * 100.0));
	}

	/** "별빛 분열 I" → "별빛 분열" (단계 줄 제목) */
	FText ArcTreeName(const FText& FirstTierName)
	{
		FString Name = FirstTierName.ToString();
		Name.RemoveFromEnd(TEXT(" I"));
		return FText::FromString(Name);
	}

	const FWHMonsterDefinitionRowStruct* ArcFindMonster(const UDataTable* Table, FName Species)
	{
		const FWHMonsterDefinitionRowStruct* Found = nullptr;
		if (Table)
		{
			Table->ForeachRow<FWHMonsterDefinitionRowStruct>(TEXT("WHRecordArchive"), [&](const FName&, const FWHMonsterDefinitionRowStruct& Row)
			{
				if (!Found && Row.SpeciesTag.GetTagName() == Species)
				{
					Found = &Row;
				}
			});
		}
		return Found;
	}

	const FWHAugmentNodeRow* ArcFindAugment(FName Id)
	{
		for (const TSoftObjectPtr<UDataTable>& Table : GetDefault<UWHRecordSettings>()->AugmentTables)
		{
			if (const UDataTable* Loaded = ArcLoadTable(Table))
			{
				if (const FWHAugmentNodeRow* Row = Loaded->FindRow<FWHAugmentNodeRow>(Id, TEXT("WHRecordArchive"), false))
				{
					return Row;
				}
			}
		}
		return nullptr;
	}

	const FWHItemDefinitionRowStruct* ArcFindItem(FName Id)
	{
		const UDataTable* Table = ArcLoadTable(GetDefault<UWHRecordSettings>()->ItemTable);
		return Table ? Table->FindRow<FWHItemDefinitionRowStruct>(Id, TEXT("WHRecordArchive"), false) : nullptr;
	}

	FLinearColor ArcRarityColor(EWHItemRarityType Rarity)
	{
		const TMap<EWHItemRarityType, FLinearColor>& Colors = GetDefault<UWHUISettings>()->CharacterInfo.RarityColors;
		const FLinearColor* Color = Colors.Find(Rarity);
		return Color ? *Color : Colors.FindRef(EWHItemRarityType::Common);
	}

	FText ArcRarityName(EWHItemRarityType Rarity)
	{
		return StaticEnum<EWHItemRarityType>()->GetDisplayNameTextByValue(static_cast<int64>(Rarity));
	}
}

// ---------------------------------------------------------------- 열기 / 닫기

void UWHRecordArchiveViewModel::Open()
{
	VisitedCollections.Reset();
	LoadedIcons.Reset();
	BuildTabs();
	RefreshTabProgress();

	// 새 칸이 있는 첫 도감 탭부터
	EWHArchiveTabType Start = EWHArchiveTabType::Augment;
	if (const UWHRecordSubsystem* Records = GetRecords())
	{
		for (EWHArchiveTabType Tab : { EWHArchiveTabType::Augment, EWHArchiveTabType::Relic, EWHArchiveTabType::Monster, EWHArchiveTabType::Achievement })
		{
			EWHCollectionType Type;
			GetCollectionType(Tab, Type);
			const bool bHasNew = Records->GetCollectionIds(Type).ContainsByPredicate([Records, Type](const FName& Id)
			{
				const FWHCollectionEntryStruct Entry = Records->GetCollectionEntry(Type, Id);
				return Entry.bUnlocked && !Entry.bSeen;
			});
			if (bHasNew)
			{
				Start = Tab;
				break;
			}
		}
	}
	SelectTab(Start);
	SetVisible(true);
}

void UWHRecordArchiveViewModel::Close()
{
	if (UWHRecordSubsystem* Records = GetRecords())
	{
		for (EWHCollectionType Type : VisitedCollections)
		{
			Records->MarkCollectionSeen(Type);
		}
	}
	VisitedCollections.Reset();
	LoadedIcons.Reset();
	Super::Close();
}

UWHRecordSubsystem* UWHRecordArchiveViewModel::GetRecords() const
{
	return UWHRecordSubsystem::Get(GetController());
}

UTexture2D* UWHRecordArchiveViewModel::LoadIcon(const TSoftObjectPtr<UTexture2D>& Icon)
{
	if (Icon.IsNull())
	{
		return nullptr;
	}
	if (const TObjectPtr<UTexture2D>* Loaded = LoadedIcons.Find(Icon.ToSoftObjectPath()))
	{
		return *Loaded;
	}
	UTexture2D* Texture = Icon.LoadSynchronous();
	LoadedIcons.Add(Icon.ToSoftObjectPath(), Texture);
	return Texture;
}

// ---------------------------------------------------------------- 탭

bool UWHRecordArchiveViewModel::GetCollectionType(EWHArchiveTabType Tab, EWHCollectionType& OutType)
{
	switch (Tab)
	{
	case EWHArchiveTabType::Augment:		OutType = EWHCollectionType::Augment; return true;
	case EWHArchiveTabType::Relic:			OutType = EWHCollectionType::Relic; return true;
	case EWHArchiveTabType::Monster:		OutType = EWHCollectionType::Monster; return true;
	case EWHArchiveTabType::Achievement:	OutType = EWHCollectionType::Achievement; return true;
	default:								return false;
	}
}

void UWHRecordArchiveViewModel::BuildTabs()
{
	if (!Tabs.IsEmpty())
	{
		return;
	}
	const FText Labels[] = {
		LOCTEXT("TabAugment", "증강"), LOCTEXT("TabRelic", "유물"), LOCTEXT("TabMonster", "몬스터"),
		LOCTEXT("TabAchievement", "업적"), LOCTEXT("TabStats", "통계"), LOCTEXT("TabSeed", "시드") };

	TArray<TObjectPtr<UWHArchiveTabViewModel>> NewTabs;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Labels); ++Index)
	{
		UWHArchiveTabViewModel* Tab = NewObject<UWHArchiveTabViewModel>(this);
		// 도감 탭과 통계·시드 사이에 구분선
		Tab->Init(Index, Labels[Index], static_cast<EWHArchiveTabType>(Index) == EWHArchiveTabType::Stats);
		Tab->OnSelectRequested.BindUObject(this, &ThisClass::HandleTabSelected);
		NewTabs.Add(Tab);
	}
	UE_MVVM_SET_PROPERTY_VALUE(Tabs, NewTabs);
}

void UWHRecordArchiveViewModel::RefreshTabProgress()
{
	const UWHRecordSubsystem* Records = GetRecords();
	for (UWHArchiveTabViewModel* Tab : Tabs)
	{
		EWHCollectionType Type;
		if (!Records || !GetCollectionType(static_cast<EWHArchiveTabType>(Tab->GetIndex()), Type))
		{
			Tab->SetProgress(FText::GetEmpty(), false);
			continue;
		}
		int32 Unlocked = 0;
		int32 Total = 0;
		bool bHasNew = false;
		for (const FName& Id : Records->GetCollectionIds(Type))
		{
			const FWHCollectionEntryStruct Entry = Records->GetCollectionEntry(Type, Id);
			++Total;
			Unlocked += Entry.bUnlocked ? 1 : 0;
			bHasNew |= Entry.bUnlocked && !Entry.bSeen;
		}
		Tab->SetProgress(FText::Format(LOCTEXT("TabCount", "{0}/{1}"), Unlocked, Total), bHasNew);
	}
}

void UWHRecordArchiveViewModel::HandleTabSelected(UWHArchiveTabViewModel* Tab)
{
	SelectTab(static_cast<EWHArchiveTabType>(Tab->GetIndex()));
}

void UWHRecordArchiveViewModel::SelectTab(EWHArchiveTabType Tab)
{
	// 떠나는 도감 탭은 확인한 것으로 (다시 오면 NEW가 없다)
	EWHCollectionType Leaving;
	if (Tab != CurrentTab && GetCollectionType(CurrentTab, Leaving) && VisitedCollections.Contains(Leaving))
	{
		if (UWHRecordSubsystem* Records = GetRecords())
		{
			Records->MarkCollectionSeen(Leaving);
		}
		RefreshTabProgress();
	}

	CurrentTab = Tab;
	CurrentFilter = 0;
	for (UWHArchiveTabViewModel* TabVM : Tabs)
	{
		TabVM->SetSelected(TabVM->GetIndex() == static_cast<int32>(Tab));
	}

	EWHCollectionType Type;
	if (GetCollectionType(Tab, Type))
	{
		VisitedCollections.Add(Type);
	}

	switch (Tab)
	{
	case EWHArchiveTabType::Augment:
		UE_MVVM_SET_PROPERTY_VALUE(HintText, LOCTEXT("HintAugment", "처음 고른 증강은 도감에 기록됩니다 · NEW 표시는 이번에 새로 기록된 칸입니다"));
		BuildAugments();
		break;
	case EWHArchiveTabType::Relic:
		UE_MVVM_SET_PROPERTY_VALUE(HintText, LOCTEXT("HintRelic", "유물은 처음 얻을 때 기록됩니다"));
		BuildRelics();
		break;
	case EWHArchiveTabType::Monster:
		UE_MVVM_SET_PROPERTY_VALUE(HintText, LOCTEXT("HintMonster", "몬스터는 처음 처치할 때 기록됩니다"));
		BuildMonsters();
		break;
	case EWHArchiveTabType::Achievement:
		UE_MVVM_SET_PROPERTY_VALUE(HintText, LOCTEXT("HintAchievement", "업적은 보상 없이 기록으로만 남습니다 · 시드를 직접 입력한 판은 기록되지 않습니다"));
		BuildAchievements();
		break;
	case EWHArchiveTabType::Stats:
		UE_MVVM_SET_PROPERTY_VALUE(HintText, LOCTEXT("HintStats", "모든 통계는 개인 기준입니다 · 시드를 직접 입력한 판은 포함하지 않습니다"));
		BuildStats();
		break;
	case EWHArchiveTabType::Seed:
		UE_MVVM_SET_PROPERTY_VALUE(HintText, LOCTEXT("HintSeed", "시드를 복사해 방을 만들 때 입력하면 같은 지도로 다시 도전할 수 있습니다"));
		BuildRuns();
		break;
	}

	const int32 NewContent = Tab == EWHArchiveTabType::Achievement ? 1 : Tab == EWHArchiveTabType::Stats ? 2 : Tab == EWHArchiveTabType::Seed ? 3 : 0;
	UE_MVVM_SET_PROPERTY_VALUE(ContentIndex, NewContent);
	UE_MVVM_SET_PROPERTY_VALUE(HeaderVisibility, ArcShowIf(GetCollectionType(Tab, Type)));
	if (Tab != EWHArchiveTabType::Relic && Tab != EWHArchiveTabType::Achievement)
	{
		SetFilters({});
	}
}

void UWHRecordArchiveViewModel::SetHeader(EWHCollectionType Type, const FText& LabelFormat)
{
	int32 Unlocked = 0;
	int32 Total = 0;
	if (const UWHRecordSubsystem* Records = GetRecords())
	{
		Records->GetCollectionProgress(Type, Unlocked, Total);
	}
	const double Ratio = Total > 0 ? static_cast<double>(Unlocked) / Total : 0.0;
	UE_MVVM_SET_PROPERTY_VALUE(UnlockedText, ArcNumber(Unlocked));
	UE_MVVM_SET_PROPERTY_VALUE(TotalText, FText::Format(LOCTEXT("TotalFormat", "/ {0}"), Total));
	UE_MVVM_SET_PROPERTY_VALUE(ProgressLabel, FText::Format(LabelFormat, ArcPercent(Ratio)));
	UE_MVVM_SET_PROPERTY_VALUE(ProgressPercent, static_cast<float>(Ratio));
}

void UWHRecordArchiveViewModel::SetFilters(const TArray<FText>& Labels)
{
	TArray<TObjectPtr<UWHArchiveFilterViewModel>> NewFilters;
	for (int32 Index = 0; Index < Labels.Num(); ++Index)
	{
		UWHArchiveFilterViewModel* Filter = NewObject<UWHArchiveFilterViewModel>(this);
		Filter->Init(Index, Labels[Index]);
		Filter->SetSelected(Index == CurrentFilter);
		Filter->OnSelectRequested.BindUObject(this, &ThisClass::HandleFilterSelected);
		NewFilters.Add(Filter);
	}
	UE_MVVM_SET_PROPERTY_VALUE(Filters, NewFilters);
	UE_MVVM_SET_PROPERTY_VALUE(FilterVisibility, ArcShowIf(!Labels.IsEmpty()));
}

void UWHRecordArchiveViewModel::HandleFilterSelected(UWHArchiveFilterViewModel* Filter)
{
	CurrentFilter = Filter->GetIndex();
	if (CurrentTab == EWHArchiveTabType::Relic)
	{
		BuildRelics();
	}
	else if (CurrentTab == EWHArchiveTabType::Achievement)
	{
		BuildAchievements();
	}
}

// ---------------------------------------------------------------- 도감 칸 공통

UWHArchiveCellViewModel* UWHRecordArchiveViewModel::MakeCell(const FWHArchiveCellData& Data)
{
	UWHArchiveCellViewModel* Cell = NewObject<UWHArchiveCellViewModel>(this);
	Cell->Set(Data);
	Cell->OnSelectRequested.BindUObject(this, &ThisClass::HandleCellSelected);
	CurrentCells.Add(Cell);
	return Cell;
}

void UWHRecordArchiveViewModel::SetSections(const TArray<UWHArchiveSectionViewModel*>& NewSections)
{
	TArray<TObjectPtr<UWHArchiveSectionViewModel>> Value(NewSections);
	UE_MVVM_SET_PROPERTY_VALUE(Sections, Value);
}

void UWHRecordArchiveViewModel::SelectFirstCell()
{
	UWHArchiveCellViewModel* First = nullptr;
	for (UWHArchiveCellViewModel* Cell : CurrentCells)
	{
		if (Cell->IsNew())
		{
			First = Cell;
			break;
		}
	}
	for (UWHArchiveCellViewModel* Cell : CurrentCells)
	{
		if (!First && !Cell->IsLocked())
		{
			First = Cell;
		}
	}
	if (!First && !CurrentCells.IsEmpty())
	{
		First = CurrentCells[0];
	}
	if (First)
	{
		HandleCellSelected(First);
	}
	else
	{
		SetDetail(nullptr, true, ArcSettings().AccentColor, FText::GetEmpty(), FText::GetEmpty(), ArcSettings().AccentColor,
			LOCTEXT("NoEntries", "표시할 항목이 없습니다."), true, FText::GetEmpty(), {});
	}
}

void UWHRecordArchiveViewModel::HandleCellSelected(UWHArchiveCellViewModel* Cell)
{
	for (UWHArchiveCellViewModel* Other : CurrentCells)
	{
		Other->SetSelected(Other == Cell);
	}
	switch (CurrentTab)
	{
	case EWHArchiveTabType::Augment:	ShowAugmentDetail(Cell->GetId()); break;
	case EWHArchiveTabType::Relic:		ShowRelicDetail(Cell->GetId()); break;
	case EWHArchiveTabType::Monster:	ShowMonsterDetail(Cell->GetId()); break;
	default:							break;
	}
}

void UWHRecordArchiveViewModel::SetDetail(UTexture2D* Icon, bool bLocked, const FLinearColor& FrameColor, const FText& Name, const FText& Kind, const FLinearColor& KindColor,
	const FText& Effect, bool bEffectDim, const FText& Flavor, const TArray<TPair<FText, FText>>& Stats)
{
	const FWHRecordArchiveSettingsStruct& Settings = ArcSettings();
	DetailIconBrush.SetResourceObject(Icon);
	if (Icon)
	{
		DetailIconBrush.ImageSize = FVector2D(Icon->GetSizeX(), Icon->GetSizeY());
	}
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(DetailIconBrush);
	UE_MVVM_SET_PROPERTY_VALUE(DetailIconVisibility, ArcShowIf(Icon != nullptr));
	UE_MVVM_SET_PROPERTY_VALUE(DetailIconColor, bLocked ? Settings.LockedIconColor : FLinearColor::White);
	UE_MVVM_SET_PROPERTY_VALUE(DetailFrameColor, FrameColor);
	UE_MVVM_SET_PROPERTY_VALUE(DetailLockVisibility, ArcShowIf(bLocked));
	UE_MVVM_SET_PROPERTY_VALUE(DetailName, Name);
	UE_MVVM_SET_PROPERTY_VALUE(DetailKind, Kind);
	UE_MVVM_SET_PROPERTY_VALUE(DetailKindColor, FSlateColor(KindColor));
	UE_MVVM_SET_PROPERTY_VALUE(DetailEffect, Effect);
	UE_MVVM_SET_PROPERTY_VALUE(DetailEffectColor, FSlateColor(bEffectDim ? Settings.TextSubColor : Settings.TextColor));
	UE_MVVM_SET_PROPERTY_VALUE(DetailFlavor, Flavor);
	UE_MVVM_SET_PROPERTY_VALUE(DetailFlavorVisibility, ArcShowIf(!Flavor.IsEmpty()));

	TArray<TObjectPtr<UWHArchiveStatRowViewModel>> Rows;
	for (const TPair<FText, FText>& Stat : Stats)
	{
		UWHArchiveStatRowViewModel* Row = NewObject<UWHArchiveStatRowViewModel>(this);
		Row->Set(Stat.Key, Stat.Value);
		Rows.Add(Row);
	}
	UE_MVVM_SET_PROPERTY_VALUE(DetailStats, Rows);
}

// ---------------------------------------------------------------- 증강

void UWHRecordArchiveViewModel::BuildAugments()
{
	CurrentCells.Reset();
	SetHeader(EWHCollectionType::Augment, LOCTEXT("AugmentProgress", "증강 도감 {0}"));

	const UWHRecordSubsystem* Records = GetRecords();
	TArray<TPair<FName, const FWHAugmentNodeRow*>> Rows;
	if (Records)
	{
		for (const FName& Id : Records->GetCollectionIds(EWHCollectionType::Augment))
		{
			if (const FWHAugmentNodeRow* Row = ArcFindAugment(Id))
			{
				Rows.Emplace(Id, Row);
			}
		}
	}

	auto MakeAugmentCell = [&](FName Id, const FWHAugmentNodeRow& Row, bool bTier, bool bArrow)
	{
		const FWHCollectionEntryStruct Entry = Records->GetCollectionEntry(EWHCollectionType::Augment, Id);
		FWHArchiveCellData Data;
		Data.Id = Id;
		Data.Icon = LoadIcon(Row.Icon);
		Data.bLocked = !Entry.bUnlocked;
		Data.bNew = Entry.bUnlocked && !Entry.bSeen;
		Data.TierText = bTier ? ArcRoman(Row.Tier) : FText::GetEmpty();
		Data.bArrow = bArrow;
		return MakeCell(Data);
	};

	TArray<UWHArchiveSectionViewModel*> NewSections;
	for (const FWHArchiveAugmentGroupStruct& Group : ArcSettings().AugmentGroups)
	{
		// 단계 줄 (같은 TreeTag, 티어 순) / 융합 마법
		TArray<FGameplayTag> TreeOrder;
		TMap<FGameplayTag, TArray<TPair<FName, const FWHAugmentNodeRow*>>> Trees;
		TArray<TPair<FName, const FWHAugmentNodeRow*>> Combos;
		for (const TPair<FName, const FWHAugmentNodeRow*>& Pair : Rows)
		{
			if (Pair.Value->SkillTag != Group.SkillTag)
			{
				continue;
			}
			if (Pair.Value->IsComboNode())
			{
				Combos.Add(Pair);
				continue;
			}
			if (!Trees.Contains(Pair.Value->TreeTag))
			{
				TreeOrder.Add(Pair.Value->TreeTag);
			}
			Trees.FindOrAdd(Pair.Value->TreeTag).Add(Pair);
		}
		if (TreeOrder.IsEmpty() && Combos.IsEmpty())
		{
			continue;
		}

		bool bTitleUsed = false;
		for (const FGameplayTag& TreeTag : TreeOrder)
		{
			TArray<TPair<FName, const FWHAugmentNodeRow*>>& Tree = Trees[TreeTag];
			Tree.StableSort([](const TPair<FName, const FWHAugmentNodeRow*>& A, const TPair<FName, const FWHAugmentNodeRow*>& B) { return A.Value->Tier < B.Value->Tier; });

			FText Title;
			FText Sub;
			if (Group.bTitleEachTree)
			{
				Title = bTitleUsed ? FText::GetEmpty() : Group.Title;
				Sub = FText::Format(LOCTEXT("TreeSub", "{0} — 단계 강화"), ArcTreeName(Tree[0].Value->DisplayName));
			}
			else
			{
				Title = bTitleUsed ? FText::GetEmpty() : FText::Format(LOCTEXT("GroupTitle", "{0} · {1}"), Group.Title, Tree[0].Value->DisplayName);
				Sub = LOCTEXT("ChainSub", "단계 강화");
			}
			bTitleUsed = true;

			TArray<UWHArchiveCellViewModel*> Cells;
			for (int32 Index = 0; Index < Tree.Num(); ++Index)
			{
				Cells.Add(MakeAugmentCell(Tree[Index].Key, *Tree[Index].Value, true, Index > 0));
			}
			UWHArchiveSectionViewModel* Section = NewObject<UWHArchiveSectionViewModel>(this);
			Section->Set(Title, FText::GetEmpty(), Sub, Cells, false);
			NewSections.Add(Section);
		}

		if (!Combos.IsEmpty())
		{
			TArray<UWHArchiveCellViewModel*> Cells;
			for (const TPair<FName, const FWHAugmentNodeRow*>& Combo : Combos)
			{
				Cells.Add(MakeAugmentCell(Combo.Key, *Combo.Value, false, false));
			}
			UWHArchiveSectionViewModel* Section = NewObject<UWHArchiveSectionViewModel>(this);
			Section->Set(bTitleUsed ? FText::GetEmpty() : Group.Title, FText::GetEmpty(), LOCTEXT("ComboSub", "융합 마법 — 스킬이 다른 마법으로 바뀝니다"), Cells, false);
			NewSections.Add(Section);
		}
	}
	SetSections(NewSections);
	SelectFirstCell();
}

void UWHRecordArchiveViewModel::ShowAugmentDetail(FName Id)
{
	const FWHAugmentNodeRow* Row = ArcFindAugment(Id);
	const UWHRecordSubsystem* Records = GetRecords();
	if (!Row || !Records)
	{
		return;
	}
	const FWHRecordArchiveSettingsStruct& Settings = ArcSettings();
	const FWHCollectionEntryStruct Entry = Records->GetCollectionEntry(EWHCollectionType::Augment, Id);

	FText Kind = Row->IsComboNode() ? LOCTEXT("KindCombo", "융합 마법") : FText::Format(LOCTEXT("KindTier", "단계 강화 {0}"), ArcRoman(Row->Tier));
	if (Row->IsComboNode() && !Row->PrerequisiteNodeID.IsNone())
	{
		if (const FWHAugmentNodeRow* Required = ArcFindAugment(Row->PrerequisiteNodeID))
		{
			Kind = FText::Format(LOCTEXT("KindRequired", "{0} · 필요: {1}"), Kind, Required->DisplayName);
		}
	}

	TArray<TPair<FText, FText>> Stats;
	if (Entry.bUnlocked)
	{
		Stats.Emplace(LOCTEXT("PickCount", "고른 횟수"), FText::Format(LOCTEXT("TimesFormat", "{0}회"), Entry.Count));
		Stats.Emplace(LOCTEXT("FirstPicked", "처음 고른 날"), ArcDate(Entry.FirstUnlocked));
	}
	else
	{
		Stats.Emplace(LOCTEXT("PickCount", "고른 횟수"), ArcDash());
	}
	SetDetail(LoadIcon(Row->Icon), !Entry.bUnlocked, Settings.AccentColor, Row->DisplayName, Kind, Settings.TextSubColor,
		Entry.bUnlocked ? Row->Description : LOCTEXT("AugmentLocked", "아직 고른 적 없는 증강입니다.\n화톳불에서 처음 고르면 기록됩니다."),
		!Entry.bUnlocked, FText::GetEmpty(), Stats);
}

// ---------------------------------------------------------------- 유물

void UWHRecordArchiveViewModel::BuildRelics()
{
	CurrentCells.Reset();
	SetHeader(EWHCollectionType::Relic, LOCTEXT("RelicProgress", "유물 도감 {0}"));

	const UWHRecordSubsystem* Records = GetRecords();
	TArray<TPair<FName, const FWHItemDefinitionRowStruct*>> Rows;
	TArray<EWHItemRarityType> Rarities;
	if (Records)
	{
		for (const FName& Id : Records->GetCollectionIds(EWHCollectionType::Relic))
		{
			if (const FWHItemDefinitionRowStruct* Row = ArcFindItem(Id))
			{
				Rows.Emplace(Id, Row);
				Rarities.AddUnique(Row->Rarity);
			}
		}
	}

	// 거르기: 전체 + 있는 등급 (낮은 등급부터)
	Rarities.Sort([](EWHItemRarityType A, EWHItemRarityType B) { return A < B; });
	TArray<FText> Labels = { LOCTEXT("FilterAll", "전체") };
	for (EWHItemRarityType Rarity : Rarities)
	{
		Labels.Add(ArcRarityName(Rarity));
	}
	if (!Labels.IsValidIndex(CurrentFilter))
	{
		CurrentFilter = 0;
	}
	SetFilters(Labels);

	const FWHRecordArchiveSettingsStruct& Settings = ArcSettings();
	TArray<UWHArchiveCellViewModel*> Cells;
	for (const TPair<FName, const FWHItemDefinitionRowStruct*>& Pair : Rows)
	{
		if (CurrentFilter > 0 && Pair.Value->Rarity != Rarities[CurrentFilter - 1])
		{
			continue;
		}
		const FWHCollectionEntryStruct Entry = Records->GetCollectionEntry(EWHCollectionType::Relic, Pair.Key);
		FWHArchiveCellData Data;
		Data.Id = Pair.Key;
		Data.Icon = LoadIcon(Pair.Value->Icon);
		Data.bLocked = !Entry.bUnlocked;
		Data.bNew = Entry.bUnlocked && !Entry.bSeen;
		Data.bShowRarity = true;
		Data.RarityColor = Entry.bUnlocked ? ArcRarityColor(Pair.Value->Rarity) : Settings.TextDimColor.CopyWithNewOpacity(0.4f);
		Cells.Add(MakeCell(Data));
	}
	UWHArchiveSectionViewModel* Section = NewObject<UWHArchiveSectionViewModel>(this);
	Section->Set(FText::GetEmpty(), FText::GetEmpty(), FText::GetEmpty(), Cells, false);
	SetSections({ Section });
	SelectFirstCell();
}

void UWHRecordArchiveViewModel::ShowRelicDetail(FName Id)
{
	const FWHItemDefinitionRowStruct* Row = ArcFindItem(Id);
	const UWHRecordSubsystem* Records = GetRecords();
	if (!Row || !Records)
	{
		return;
	}
	const FWHRecordArchiveSettingsStruct& Settings = ArcSettings();
	const FWHCollectionEntryStruct Entry = Records->GetCollectionEntry(EWHCollectionType::Relic, Id);
	if (!Entry.bUnlocked)
	{
		SetDetail(LoadIcon(Row->Icon), true, Settings.AccentColor, LOCTEXT("Unknown", "? ? ?"), LOCTEXT("KindRelic", "유물"), Settings.TextSubColor,
			LOCTEXT("RelicLocked", "아직 얻지 못한 유물입니다.\n처음 얻으면 기록됩니다."), true, FText::GetEmpty(),
			{ { LOCTEXT("GotCount", "얻은 횟수"), ArcDash() } });
		return;
	}

	const FLinearColor Color = ArcRarityColor(Row->Rarity);
	SetDetail(LoadIcon(Row->Icon), false, Color, Row->DisplayName, FText::Format(LOCTEXT("KindRarityRelic", "{0} 유물"), ArcRarityName(Row->Rarity)), Color,
		Row->EffectDescription.IsEmpty() ? Row->Description : Row->EffectDescription, false, Row->FlavorText,
		{ { LOCTEXT("GotCount", "얻은 횟수"), FText::Format(LOCTEXT("TimesFormat", "{0}회"), Entry.Count) },
		  { LOCTEXT("FirstGot", "처음 얻은 날"), ArcDate(Entry.FirstUnlocked) } });
}

// ---------------------------------------------------------------- 몬스터

void UWHRecordArchiveViewModel::BuildMonsters()
{
	CurrentCells.Reset();
	SetHeader(EWHCollectionType::Monster, LOCTEXT("MonsterProgress", "몬스터 도감 {0}"));

	const UWHRecordSubsystem* Records = GetRecords();
	const UDataTable* Table = ArcLoadTable(GetDefault<UWHRecordSettings>()->MonsterTable);
	UTexture2D* Fallback = LoadIcon(ArcSettings().MonsterFallbackIcon);

	// 칸 키 = 행 이름 (상세에서 행을 찾는다). 해금 여부는 종류 태그로
	TArray<UWHArchiveCellViewModel*> Groups[2];
	int32 Unlocked[2] = { 0, 0 };
	if (Records && Table)
	{
		Table->ForeachRow<FWHMonsterDefinitionRowStruct>(TEXT("WHRecordArchive"), [&](const FName& RowName, const FWHMonsterDefinitionRowStruct& Row)
		{
			if (!Row.SpeciesTag.IsValid())
			{
				return;
			}
			const FWHCollectionEntryStruct Entry = Records->GetCollectionEntry(EWHCollectionType::Monster, Row.SpeciesTag.GetTagName());
			UTexture2D* Icon = LoadIcon(Row.Icon);
			FWHArchiveCellData Data;
			Data.Id = RowName;
			Data.Icon = Icon ? Icon : Fallback;
			Data.bLocked = !Entry.bUnlocked;
			Data.bNew = Entry.bUnlocked && !Entry.bSeen;
			Data.Name = Entry.bUnlocked ? Row.DisplayName : LOCTEXT("Unknown", "? ? ?");
			Data.bBoss = Row.bIsBoss;
			const int32 GroupIndex = Row.bIsBoss ? 1 : 0;
			Groups[GroupIndex].Add(MakeCell(Data));
			Unlocked[GroupIndex] += Entry.bUnlocked ? 1 : 0;
		});
	}

	const FText Titles[2] = { LOCTEXT("MonsterNormal", "일반"), LOCTEXT("MonsterBoss", "보스") };
	TArray<UWHArchiveSectionViewModel*> NewSections;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		if (Groups[Index].IsEmpty())
		{
			continue;
		}
		UWHArchiveSectionViewModel* Section = NewObject<UWHArchiveSectionViewModel>(this);
		Section->Set(Titles[Index], FText::Format(LOCTEXT("SectionCount", "{0} / {1}"), Unlocked[Index], Groups[Index].Num()), FText::GetEmpty(), Groups[Index], true);
		NewSections.Add(Section);
	}
	SetSections(NewSections);
	SelectFirstCell();
}

void UWHRecordArchiveViewModel::ShowMonsterDetail(FName Id)
{
	const UDataTable* Table = ArcLoadTable(GetDefault<UWHRecordSettings>()->MonsterTable);
	const FWHMonsterDefinitionRowStruct* Row = Table ? Table->FindRow<FWHMonsterDefinitionRowStruct>(Id, TEXT("WHRecordArchive"), false) : nullptr;
	const UWHRecordSubsystem* Records = GetRecords();
	if (!Row || !Records)
	{
		return;
	}
	const FWHRecordArchiveSettingsStruct& Settings = ArcSettings();
	const FName Species = Row->SpeciesTag.GetTagName();
	const FWHCollectionEntryStruct Entry = Records->GetCollectionEntry(EWHCollectionType::Monster, Species);
	UTexture2D* Icon = LoadIcon(Row->Icon);
	if (!Icon)
	{
		Icon = LoadIcon(Settings.MonsterFallbackIcon);
	}
	const FLinearColor KindColor = Row->bIsBoss ? Settings.BossColor : Settings.TextSubColor;
	const FText Kind = Row->bIsBoss ? LOCTEXT("KindBoss", "보스") : LOCTEXT("KindMonster", "일반 몬스터");

	if (!Entry.bUnlocked)
	{
		SetDetail(Icon, true, Row->bIsBoss ? Settings.BossColor : Settings.AccentColor, LOCTEXT("Unknown", "? ? ?"), Kind, KindColor,
			LOCTEXT("MonsterLocked", "아직 처치한 적 없는 몬스터입니다.\n처음 처치하면 기록됩니다."), true, FText::GetEmpty(),
			{ { LOCTEXT("KillCount", "처치한 수"), ArcDash() } });
		return;
	}
	SetDetail(Icon, false, Row->bIsBoss ? Settings.BossColor : Settings.AccentColor, Row->DisplayName, Kind, KindColor, Row->Description, false, FText::GetEmpty(),
		{ { LOCTEXT("KillCount", "처치한 수"), FText::Format(LOCTEXT("KillFormat", "{0}마리"), Entry.Count) },
		  { LOCTEXT("KilledBy", "나를 쓰러뜨린 횟수"), FText::Format(LOCTEXT("TimesFormat", "{0}회"), Records->GetKilledByCount(Species)) },
		  { LOCTEXT("FirstMet", "처음 만난 날"), ArcDate(Entry.FirstUnlocked) } });
}

// ---------------------------------------------------------------- 업적

void UWHRecordArchiveViewModel::BuildAchievements()
{
	CurrentCells.Reset();
	SetHeader(EWHCollectionType::Achievement, LOCTEXT("AchievementProgress", "업적 달성률 {0}"));
	SetFilters({ LOCTEXT("FilterAll", "전체"), LOCTEXT("FilterDone", "달성"), LOCTEXT("FilterNotDone", "미달성") });

	const UWHRecordSubsystem* Records = GetRecords();
	const UDataTable* Table = ArcLoadTable(GetDefault<UWHRecordSettings>()->AchievementTable);
	TArray<TObjectPtr<UWHArchiveAchievementViewModel>> Done;
	TArray<TObjectPtr<UWHArchiveAchievementViewModel>> NotDone;
	if (Records && Table)
	{
		Table->ForeachRow<FWHAchievementRowStruct>(TEXT("WHRecordArchive"), [&](const FName& RowName, const FWHAchievementRowStruct& Row)
		{
			const FWHCollectionEntryStruct Entry = Records->GetCollectionEntry(EWHCollectionType::Achievement, RowName);
			if ((CurrentFilter == 1 && !Entry.bUnlocked) || (CurrentFilter == 2 && Entry.bUnlocked))
			{
				return;
			}
			FWHArchiveAchievementData Data;
			Data.Icon = LoadIcon(Row.Icon);
			Data.bDone = Entry.bUnlocked;
			Data.bHidden = Row.bHidden && !Entry.bUnlocked;
			Data.bNew = Entry.bUnlocked && !Entry.bSeen;
			Data.Name = Data.bHidden ? LOCTEXT("Unknown", "? ? ?") : Row.DisplayName;
			Data.Description = Data.bHidden ? LOCTEXT("HiddenAchievement", "숨겨진 업적 — 달성하면 공개됩니다") : Row.Description;
			Data.DateText = FText::Format(LOCTEXT("DoneDate", "{0} 달성"), ArcDate(Entry.FirstUnlocked));

			int64 Current = 0;
			int64 Target = 0;
			EWHAchievementConditionType ConditionType;
			if (!Data.bDone && !Data.bHidden && Records->GetAchievementProgress(Row, Current, Target, ConditionType))
			{
				Data.bHasProgress = true;
				Data.ProgressLabel = ConditionType == EWHAchievementConditionType::RunStat ? LOCTEXT("ProgressBest", "최고 기록")
					: ConditionType == EWHAchievementConditionType::CollectionRatio ? LOCTEXT("ProgressCollection", "도감")
					: LOCTEXT("ProgressTotal", "누적");
				Data.ProgressPercent = Target > 0 ? FMath::Clamp(static_cast<float>(Current) / Target, 0.f, 1.f) : 0.f;
				Data.ProgressText = FText::Format(LOCTEXT("ProgressFormat", "{0} / {1}"), ArcNumber(FMath::Min(Current, Target)), ArcNumber(Target));
			}

			UWHArchiveAchievementViewModel* Card = NewObject<UWHArchiveAchievementViewModel>(this);
			Card->Set(Data);
			// 달성한 것이 앞 (그중 새로 달성한 것이 맨 앞)
			if (Data.bNew)
			{
				Done.Insert(Card, 0);
			}
			else
			{
				(Data.bDone ? Done : NotDone).Add(Card);
			}
		});
	}
	Done.Append(NotDone);
	UE_MVVM_SET_PROPERTY_VALUE(Achievements, Done);
}

// ---------------------------------------------------------------- 통계

void UWHRecordArchiveViewModel::BuildStats()
{
	const UWHRecordSubsystem* Records = GetRecords();
	if (!Records)
	{
		return;
	}
	auto T = [Records](EWHStatType Type) { return Records->GetTotalStat(Type); };
	auto B = [Records](EWHStatType Type) { return Records->GetBestStat(Type); };
	auto Pair2 = [](int64 A, int64 C) { return FText::Format(LOCTEXT("PairFormat", "{0} / {1}"), ArcNumber(A), ArcNumber(C)); };
	auto MakeRow = [this](const FText& Label, const FText& Value, const FText& Second)
	{
		UWHArchiveStatRowViewModel* Row = NewObject<UWHArchiveStatRowViewModel>(this);
		Row->Set(Label, Value, Second);
		return Row;
	};

	// 맨 위 큰 숫자
	const int64 Fastest = Records->GetFastestClearSeconds();
	const int64 BestFloor = B(EWHStatType::FloorsReached);
	TArray<TObjectPtr<UWHArchiveStatRowViewModel>> NewHighlights = {
		MakeRow(LOCTEXT("HlRuns", "플레이한 판"), ArcNumber(T(EWHStatType::RunsPlayed)), LOCTEXT("UnitRun", "판")),
		MakeRow(LOCTEXT("HlClears", "클리어"), ArcNumber(T(EWHStatType::RunsCleared)), LOCTEXT("UnitTimes", "회")),
		MakeRow(LOCTEXT("HlWinRate", "승률"), ArcNumber(FMath::RoundToInt(Records->GetWinRate() * 100.f)), LOCTEXT("UnitPercent", "%")),
		MakeRow(LOCTEXT("HlFastest", "최단 클리어"), Fastest > 0 ? ArcDuration(Fastest) : ArcDash(), FText::GetEmpty()),
		MakeRow(LOCTEXT("HlBestFloor", "최고 도달 층"), BestFloor > 0 ? ArcNumber(BestFloor) : ArcDash(), BestFloor > 0 ? LOCTEXT("UnitFloor", "층") : FText::GetEmpty()) };
	UE_MVVM_SET_PROPERTY_VALUE(Highlights, NewHighlights);

	// 가장 많이 고른 증강 / 나를 가장 많이 쓰러뜨린 적
	FName PickedId;
	int32 PickedCount = 0;
	const FWHAugmentNodeRow* Picked = Records->GetMostPickedAugment(PickedId, PickedCount) ? ArcFindAugment(PickedId) : nullptr;
	UTexture2D* PickedIcon = Picked ? LoadIcon(Picked->Icon) : nullptr;
	MostPickedIconBrush.SetResourceObject(PickedIcon);
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(MostPickedIconBrush);
	UE_MVVM_SET_PROPERTY_VALUE(MostPickedIconVisibility, ArcShowIf(PickedIcon != nullptr));
	UE_MVVM_SET_PROPERTY_VALUE(MostPickedName, Picked ? Picked->DisplayName : LOCTEXT("None", "아직 없음"));
	UE_MVVM_SET_PROPERTY_VALUE(MostPickedCount, Picked ? FText::Format(LOCTEXT("TimesFormat", "{0}회"), PickedCount) : FText::GetEmpty());

	FName Species;
	int32 KilledCount = 0;
	const FWHMonsterDefinitionRowStruct* Killer = Records->GetMostKilledBy(Species, KilledCount)
		? ArcFindMonster(ArcLoadTable(GetDefault<UWHRecordSettings>()->MonsterTable), Species) : nullptr;
	UTexture2D* KillerIcon = Killer ? LoadIcon(Killer->Icon) : nullptr;
	if (Killer && !KillerIcon)
	{
		KillerIcon = LoadIcon(ArcSettings().MonsterFallbackIcon);
	}
	KilledByIconBrush.SetResourceObject(KillerIcon);
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(KilledByIconBrush);
	UE_MVVM_SET_PROPERTY_VALUE(KilledByIconVisibility, ArcShowIf(KillerIcon != nullptr));
	UE_MVVM_SET_PROPERTY_VALUE(KilledByName, Killer ? Killer->DisplayName : LOCTEXT("None", "아직 없음"));
	UE_MVVM_SET_PROPERTY_VALUE(KilledByCount, Killer ? FText::Format(LOCTEXT("TimesFormat", "{0}회"), KilledCount) : FText::GetEmpty());

	// 표
	const FText TotalColumn = LOCTEXT("ColumnTotal", "누적");
	const FText BestColumn = LOCTEXT("ColumnBest", "최고치");
	auto Group = [this](const FText& Title, const FText& First, const FText& Second, const TArray<UWHArchiveStatRowViewModel*>& Rows)
	{
		UWHArchiveStatGroupViewModel* StatGroup = NewObject<UWHArchiveStatGroupViewModel>(this);
		StatGroup->Set(Title, First, Second, Rows);
		return StatGroup;
	};
	auto TotalBest = [&](const FText& Label, EWHStatType Type) { return MakeRow(Label, ArcNumber(T(Type)), ArcNumber(B(Type))); };
	auto TotalOnly = [&](const FText& Label, const FText& Value) { return MakeRow(Label, Value, ArcDash()); };
	// 한 방 최대처럼 합산하지 않는 값은 지금까지의 최대가 곧 누적 기준 값
	auto MaxBoth = [&](const FText& Label, EWHStatType Type) { return MakeRow(Label, ArcNumber(B(Type)), ArcNumber(B(Type))); };
	auto Triple = [](int64 A, int64 C, int64 D) { return FText::Format(LOCTEXT("TripleFormat", "{0} / {1} / {2}"), ArcNumber(A), ArcNumber(C), ArcNumber(D)); };

	const int64 Dodges = T(EWHStatType::DodgesUsed);
	TArray<TObjectPtr<UWHArchiveStatGroupViewModel>> Left = {
		Group(LOCTEXT("GroupCombat", "전투"), TotalColumn, BestColumn, {
			TotalBest(LOCTEXT("StatKills", "처치한 몬스터"), EWHStatType::MonstersKilled),
			TotalOnly(LOCTEXT("StatBossKills", "처치한 보스"), ArcNumber(T(EWHStatType::BossesKilled))),
			TotalBest(LOCTEXT("StatDamageDealt", "입힌 대미지"), EWHStatType::DamageDealt),
			MaxBoth(LOCTEXT("StatMaxHitDealt", "한 방 최대 대미지"), EWHStatType::MaxHitDealt),
			MakeRow(LOCTEXT("StatAttacks", "기본 공격 / 스킬1 / 스킬2"),
				Triple(T(EWHStatType::BasicAttacksUsed), T(EWHStatType::Skill1Used), T(EWHStatType::Skill2Used)),
				Triple(B(EWHStatType::BasicAttacksUsed), B(EWHStatType::Skill1Used), B(EWHStatType::Skill2Used))),
			TotalBest(LOCTEXT("StatDashes", "대시"), EWHStatType::DashesUsed),
			MakeRow(LOCTEXT("StatPerfectDodges", "저스트 회피 (성공 / 입력)"), Pair2(T(EWHStatType::PerfectDodges), Dodges),
				Pair2(B(EWHStatType::PerfectDodges), B(EWHStatType::DodgesUsed))),
			MakeRow(LOCTEXT("StatPerfectDodgeRate", "저스트 회피 성공률"), Dodges > 0 ? ArcPercent(static_cast<double>(T(EWHStatType::PerfectDodges)) / Dodges) : ArcDash(),
				Dodges > 0 ? ArcPercent(Records->GetBestPerfectDodgeRate()) : ArcDash()) }) };

	TArray<TObjectPtr<UWHArchiveStatGroupViewModel>> Right = {
		Group(LOCTEXT("GroupSurvival", "생존"), TotalColumn, BestColumn, {
			TotalBest(LOCTEXT("StatDamageTaken", "입은 대미지"), EWHStatType::DamageTaken),
			MaxBoth(LOCTEXT("StatMaxHitTaken", "한 방 최대 피격"), EWHStatType::MaxHitTaken),
			TotalBest(LOCTEXT("StatHealed", "회복한 체력"), EWHStatType::HealthHealed),
			TotalOnly(LOCTEXT("StatDeaths", "쓰러진 횟수"), ArcNumber(T(EWHStatType::Deaths))),
			TotalOnly(LOCTEXT("StatRevives", "부활 (유물 + 화톳불)"), FText::Format(LOCTEXT("PlusFormat", "{0} + {1}"),
				ArcNumber(T(EWHStatType::RevivesByRelic)), ArcNumber(T(EWHStatType::RevivesAtBonfire)))) }),
		Group(LOCTEXT("GroupExplore", "탐험 · 수집"), TotalColumn, BestColumn, {
			MakeRow(LOCTEXT("StatFloors", "오른 층"), ArcNumber(T(EWHStatType::FloorsReached)),
				BestFloor > 0 ? FText::Format(LOCTEXT("FloorFormat", "{0}층"), BestFloor) : ArcDash()),
			TotalBest(LOCTEXT("StatRooms", "돌파한 방"), EWHStatType::RoomsCleared),
			MakeRow(LOCTEXT("StatPlayTime", "탐험 시간"), ArcDuration(T(EWHStatType::PlaySeconds)), ArcDuration(B(EWHStatType::PlaySeconds))),
			TotalBest(LOCTEXT("StatChests", "연 상자"), EWHStatType::ChestsOpened),
			TotalBest(LOCTEXT("StatRelics", "얻은 유물"), EWHStatType::RelicsAcquired) }),
		Group(LOCTEXT("GroupParty", "인원별"), LOCTEXT("ColumnPlayed", "플레이"), LOCTEXT("ColumnCleared", "클리어"), {
			MakeRow(LOCTEXT("PartySolo", "혼자"), ArcNumber(T(EWHStatType::RunsPlayedSolo)), ArcNumber(T(EWHStatType::RunsClearedSolo))),
			MakeRow(LOCTEXT("PartyDuo", "2인"), ArcNumber(T(EWHStatType::RunsPlayedDuo)), ArcNumber(T(EWHStatType::RunsClearedDuo))),
			MakeRow(LOCTEXT("PartyTrio", "3인"), ArcNumber(T(EWHStatType::RunsPlayedTrio)), ArcNumber(T(EWHStatType::RunsClearedTrio))) }) };

	UE_MVVM_SET_PROPERTY_VALUE(LeftStatGroups, Left);
	UE_MVVM_SET_PROPERTY_VALUE(RightStatGroups, Right);
}

// ---------------------------------------------------------------- 시드

void UWHRecordArchiveViewModel::BuildRuns()
{
	const FWHRecordArchiveSettingsStruct& Settings = ArcSettings();
	const UWHRecordSubsystem* Records = GetRecords();
	TArray<TObjectPtr<UWHArchiveRunViewModel>> NewRuns;
	if (Records)
	{
		const TArray<FWHRunRecordStruct>& Recent = Records->GetRecentRuns();
		for (int32 Index = 0; Index < Recent.Num(); ++Index)
		{
			const FWHRunRecordStruct& Run = Recent[Index];
			FText Outcome = LOCTEXT("OutcomeAbandoned", "이탈");
			FLinearColor Color = Settings.AbandonedColor;
			if (Run.Outcome == EWHRecordOutcomeType::Cleared)
			{
				Outcome = LOCTEXT("OutcomeCleared", "클리어");
				Color = Settings.ClearedColor;
			}
			else if (Run.Outcome == EWHRecordOutcomeType::Wiped)
			{
				Outcome = LOCTEXT("OutcomeWiped", "전멸");
				Color = Settings.WipedColor;
			}
			const FText* Element = Settings.ElementNames.Find(Run.Element);
			const FText ElementText = Element ? *Element : Run.Element.IsNone() ? ArcDash() : FText::FromName(Run.Element);
			const FText Summary = FText::Format(LOCTEXT("RunSummary", "{0} · {1}인 · {2}층 도달 · {3}"),
				ElementText, Run.PartySize, Run.FloorReached, ArcDuration(Run.PlaySeconds));
			const FText Ago = Index == 0 ? LOCTEXT("AgoLatest", "가장 최근") : FText::Format(LOCTEXT("AgoFormat", "{0}판 전"), Index + 1);

			UWHArchiveRunViewModel* RunVM = NewObject<UWHArchiveRunViewModel>(this);
			RunVM->Set(Index, Outcome, Color, Ago, FText::FromString(Run.Date.ToString(TEXT("%Y.%m.%d %H:%M"))),
				FText::AsCultureInvariant(FString::FromInt(Run.Seed)), Summary, Run.bCustomSeed);
			RunVM->OnSelectRequested.BindUObject(this, &ThisClass::HandleRunSelected);
			NewRuns.Add(RunVM);
		}
	}
	UE_MVVM_SET_PROPERTY_VALUE(Runs, NewRuns);
	UE_MVVM_SET_PROPERTY_VALUE(NoRunsVisibility, ArcShowIf(NewRuns.IsEmpty()));
	UE_MVVM_SET_PROPERTY_VALUE(RunDetailVisibility, ArcShowIf(!NewRuns.IsEmpty()));
	SelectRun(0);
}

void UWHRecordArchiveViewModel::HandleRunSelected(UWHArchiveRunViewModel* Run)
{
	SelectRun(Run->GetIndex());
}

void UWHRecordArchiveViewModel::SelectRun(int32 Index)
{
	const UWHRecordSubsystem* Records = GetRecords();
	if (!Records || !Records->GetRecentRuns().IsValidIndex(Index))
	{
		TArray<TObjectPtr<UWHArchiveFloorViewModel>> Empty;
		UE_MVVM_SET_PROPERTY_VALUE(Floors, Empty);
		return;
	}
	SelectedRun = Index;
	for (UWHArchiveRunViewModel* Run : Runs)
	{
		Run->SetSelected(Run->GetIndex() == Index);
	}

	const FWHRunRecordStruct& Run = Records->GetRecentRuns()[Index];
	UE_MVVM_SET_PROPERTY_VALUE(SelectedSeedText, FText::AsCultureInvariant(FString::FromInt(Run.Seed)));
	UE_MVVM_SET_PROPERTY_VALUE(CopyLabel, LOCTEXT("CopySeed", "시드 복사"));

	TArray<TObjectPtr<UWHArchiveFloorViewModel>> NewFloors;
	for (const FWHFloorMapStruct& Map : Run.FloorMaps)
	{
		UWHArchiveFloorViewModel* Floor = NewObject<UWHArchiveFloorViewModel>(this);
		Floor->Set(Map);
		NewFloors.Add(Floor);
	}
	UE_MVVM_SET_PROPERTY_VALUE(Floors, NewFloors);
}

void UWHRecordArchiveViewModel::CopySeed()
{
	const UWHRecordSubsystem* Records = GetRecords();
	if (Records && Records->GetRecentRuns().IsValidIndex(SelectedRun))
	{
		FPlatformApplicationMisc::ClipboardCopy(*FString::FromInt(Records->GetRecentRuns()[SelectedRun].Seed));
		UE_MVVM_SET_PROPERTY_VALUE(CopyLabel, LOCTEXT("Copied", "복사했습니다"));
	}
}

#undef LOCTEXT_NAMESPACE
