#include "WHArchiveEntryViewModels.h"
#include "Engine/Texture2D.h"
#include "WH/UI/Core/WHUISettings.h"

namespace
{
	const FWHRecordArchiveSettingsStruct& ArchiveSettings()
	{
		return GetDefault<UWHUISettings>()->RecordArchive;
	}

	ESlateVisibility ShowIf(bool bShow)
	{
		return bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	}

	void SetBrushTexture(FSlateBrush& Brush, UTexture2D* Texture)
	{
		Brush.SetResourceObject(Texture);
		if (Texture)
		{
			Brush.ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
		}
	}
}

// ---------------------------------------------------------------- 탭

void UWHArchiveTabViewModel::Init(int32 InIndex, const FText& InLabel, bool bDividerAbove)
{
	RowIndex = InIndex;
	UE_MVVM_SET_PROPERTY_VALUE(Label, InLabel);
	UE_MVVM_SET_PROPERTY_VALUE(DividerVisibility, ShowIf(bDividerAbove));
	SetSelected(false);
}

void UWHArchiveTabViewModel::SetProgress(const FText& InCountText, bool bHasNew)
{
	UE_MVVM_SET_PROPERTY_VALUE(CountText, InCountText);
	UE_MVVM_SET_PROPERTY_VALUE(NewVisibility, ShowIf(bHasNew));
}

void UWHArchiveTabViewModel::SetSelected(bool bInSelected)
{
	UE_MVVM_SET_PROPERTY_VALUE(SelectedVisibility, ShowIf(bInSelected));
	UE_MVVM_SET_PROPERTY_VALUE(LabelColor, FSlateColor(bInSelected ? ArchiveSettings().TextColor : ArchiveSettings().TextSubColor));
}

void UWHArchiveTabViewModel::Select()
{
	OnSelectRequested.ExecuteIfBound(this);
}

// ---------------------------------------------------------------- 도감 칸

void UWHArchiveCellViewModel::Set(const FWHArchiveCellData& Data)
{
	const FWHRecordArchiveSettingsStruct& Settings = ArchiveSettings();
	Id = Data.Id;
	bLocked = Data.bLocked;
	bNew = Data.bNew;

	SetBrushTexture(IconBrush, Data.Icon);
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(IconBrush);
	UE_MVVM_SET_PROPERTY_VALUE(IconVisibility, ShowIf(Data.Icon != nullptr));
	UE_MVVM_SET_PROPERTY_VALUE(IconColor, Data.bLocked ? Settings.LockedIconColor : FLinearColor::White);
	UE_MVVM_SET_PROPERTY_VALUE(LockVisibility, ShowIf(Data.bLocked));
	UE_MVVM_SET_PROPERTY_VALUE(NewVisibility, ShowIf(Data.bNew));
	UE_MVVM_SET_PROPERTY_VALUE(TierText, Data.TierText);
	UE_MVVM_SET_PROPERTY_VALUE(TierVisibility, ShowIf(!Data.TierText.IsEmpty()));
	UE_MVVM_SET_PROPERTY_VALUE(RarityColor, Data.RarityColor);
	UE_MVVM_SET_PROPERTY_VALUE(RarityVisibility, ShowIf(Data.bShowRarity));
	UE_MVVM_SET_PROPERTY_VALUE(Name, Data.Name);
	UE_MVVM_SET_PROPERTY_VALUE(NameColor, FSlateColor(Data.bLocked ? Settings.TextDimColor : Settings.TextColor));
	UE_MVVM_SET_PROPERTY_VALUE(BossVisibility, ShowIf(Data.bBoss));
	UE_MVVM_SET_PROPERTY_VALUE(ArrowVisibility, ShowIf(Data.bArrow));
	SetSelected(false);
}

void UWHArchiveCellViewModel::SetSelected(bool bInSelected)
{
	UE_MVVM_SET_PROPERTY_VALUE(SelectedVisibility, ShowIf(bInSelected));
}

void UWHArchiveCellViewModel::Select()
{
	OnSelectRequested.ExecuteIfBound(this);
}

// ---------------------------------------------------------------- 구역

void UWHArchiveSectionViewModel::Set(const FText& InTitle, const FText& InCount, const FText& InSub, const TArray<UWHArchiveCellViewModel*>& InCells, bool bMonster)
{
	UE_MVVM_SET_PROPERTY_VALUE(Title, InTitle);
	UE_MVVM_SET_PROPERTY_VALUE(CountText, InCount);
	UE_MVVM_SET_PROPERTY_VALUE(TitleVisibility, ShowIf(!InTitle.IsEmpty()));
	UE_MVVM_SET_PROPERTY_VALUE(SubText, InSub);
	UE_MVVM_SET_PROPERTY_VALUE(SubVisibility, ShowIf(!InSub.IsEmpty()));

	TArray<TObjectPtr<UWHArchiveCellViewModel>> NewCells(InCells);
	TArray<TObjectPtr<UWHArchiveCellViewModel>> Empty;
	UE_MVVM_SET_PROPERTY_VALUE(Cells, bMonster ? Empty : NewCells);
	UE_MVVM_SET_PROPERTY_VALUE(MonsterCells, bMonster ? NewCells : Empty);
}

// ---------------------------------------------------------------- 통계

void UWHArchiveStatRowViewModel::Set(const FText& InLabel, const FText& InValue, const FText& InSecond)
{
	UE_MVVM_SET_PROPERTY_VALUE(Label, InLabel);
	UE_MVVM_SET_PROPERTY_VALUE(ValueText, InValue);
	UE_MVVM_SET_PROPERTY_VALUE(SecondText, InSecond);
	UE_MVVM_SET_PROPERTY_VALUE(SecondVisibility, ShowIf(!InSecond.IsEmpty()));
}

void UWHArchiveStatGroupViewModel::Set(const FText& InTitle, const FText& InFirstColumn, const FText& InSecondColumn, const TArray<UWHArchiveStatRowViewModel*>& InRows)
{
	UE_MVVM_SET_PROPERTY_VALUE(Title, InTitle);
	UE_MVVM_SET_PROPERTY_VALUE(FirstColumnText, InFirstColumn);
	UE_MVVM_SET_PROPERTY_VALUE(SecondColumnText, InSecondColumn);
	TArray<TObjectPtr<UWHArchiveStatRowViewModel>> NewRows(InRows);
	UE_MVVM_SET_PROPERTY_VALUE(Rows, NewRows);
}

// ---------------------------------------------------------------- 거르기

void UWHArchiveFilterViewModel::Init(int32 InIndex, const FText& InLabel)
{
	RowIndex = InIndex;
	UE_MVVM_SET_PROPERTY_VALUE(Label, InLabel);
	SetSelected(false);
}

void UWHArchiveFilterViewModel::SetSelected(bool bInSelected)
{
	UE_MVVM_SET_PROPERTY_VALUE(SelectedVisibility, ShowIf(bInSelected));
	UE_MVVM_SET_PROPERTY_VALUE(LabelColor, FSlateColor(bInSelected ? ArchiveSettings().TextColor : ArchiveSettings().TextSubColor));
}

void UWHArchiveFilterViewModel::Select()
{
	OnSelectRequested.ExecuteIfBound(this);
}

// ---------------------------------------------------------------- 업적

void UWHArchiveAchievementViewModel::Set(const FWHArchiveAchievementData& Data)
{
	const FWHRecordArchiveSettingsStruct& Settings = ArchiveSettings();
	bDone = Data.bDone;

	SetBrushTexture(IconBrush, Data.Icon);
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(IconBrush);
	UE_MVVM_SET_PROPERTY_VALUE(IconVisibility, ShowIf(Data.Icon != nullptr && !Data.bHidden));
	UE_MVVM_SET_PROPERTY_VALUE(IconColor, Data.bDone ? FLinearColor::White : Settings.LockedIconColor);
	UE_MVVM_SET_PROPERTY_VALUE(LockVisibility, ShowIf(!Data.bDone));
	UE_MVVM_SET_PROPERTY_VALUE(Name, Data.Name);
	UE_MVVM_SET_PROPERTY_VALUE(Description, Data.Description);
	UE_MVVM_SET_PROPERTY_VALUE(DescriptionColor, FSlateColor(Data.bDone ? Settings.TextSubColor : Settings.TextDimColor));
	UE_MVVM_SET_PROPERTY_VALUE(DateText, Data.DateText);
	UE_MVVM_SET_PROPERTY_VALUE(DateVisibility, ShowIf(Data.bDone));
	UE_MVVM_SET_PROPERTY_VALUE(ProgressVisibility, ShowIf(!Data.bDone && Data.bHasProgress));
	UE_MVVM_SET_PROPERTY_VALUE(ProgressLabel, Data.ProgressLabel);
	UE_MVVM_SET_PROPERTY_VALUE(ProgressPercent, Data.ProgressPercent);
	UE_MVVM_SET_PROPERTY_VALUE(ProgressText, Data.ProgressText);
	UE_MVVM_SET_PROPERTY_VALUE(NewVisibility, ShowIf(Data.bNew));
}

// ---------------------------------------------------------------- 시드 탭

void UWHArchiveRunViewModel::Set(int32 InIndex, const FText& InOutcome, const FLinearColor& InOutcomeColor, const FText& InAgo, const FText& InDate,
	const FText& InSeed, const FText& InSummary, bool bCustomSeed)
{
	RowIndex = InIndex;
	UE_MVVM_SET_PROPERTY_VALUE(OutcomeText, InOutcome);
	UE_MVVM_SET_PROPERTY_VALUE(OutcomeColor, FSlateColor(InOutcomeColor));
	UE_MVVM_SET_PROPERTY_VALUE(OutcomeFrameColor, InOutcomeColor);
	UE_MVVM_SET_PROPERTY_VALUE(AgoText, InAgo);
	UE_MVVM_SET_PROPERTY_VALUE(DateText, InDate);
	UE_MVVM_SET_PROPERTY_VALUE(SeedText, InSeed);
	UE_MVVM_SET_PROPERTY_VALUE(SummaryText, InSummary);
	UE_MVVM_SET_PROPERTY_VALUE(CustomSeedVisibility, ShowIf(bCustomSeed));
	SetSelected(false);
}

void UWHArchiveRunViewModel::SetSelected(bool bInSelected)
{
	UE_MVVM_SET_PROPERTY_VALUE(SelectedVisibility, ShowIf(bInSelected));
}

void UWHArchiveRunViewModel::Select()
{
	OnSelectRequested.ExecuteIfBound(this);
}

void UWHArchiveFloorViewModel::Set(const FWHFloorMapStruct& InMap)
{
	UE_MVVM_SET_PROPERTY_VALUE(FloorText, FText::Format(NSLOCTEXT("WHRecordArchive", "FloorLabel", "{0}층"), InMap.Floor));
	Map = InMap;
	UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Map);
}
