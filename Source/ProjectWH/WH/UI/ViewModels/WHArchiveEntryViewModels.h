#pragma once

#include "CoreMinimal.h"
#include "MVVMViewModelBase.h"
#include "Components/SlateWrapperTypes.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateColor.h"
#include "WH/Record/WHRecordTypes.h"
#include "WHArchiveEntryViewModels.generated.h"

class UTexture2D;

/*
 * 기록 보관소(UWHRecordArchiveViewModel)의 목록 칸 뷰모델들. 값은 보관소 뷰모델이 채운다.
 * 누르면 OnSelectRequested로 보관소 뷰모델에 알린다.
 */

/** 왼쪽 탭 한 줄 (증강 / 유물 / 몬스터 / 업적 / 통계 / 시드) */
UCLASS()
class PROJECTWH_API UWHArchiveTabViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void Init(int32 InIndex, const FText& InLabel, bool bDividerAbove);
	void SetProgress(const FText& InCountText, bool bHasNew);
	void SetSelected(bool bInSelected);
	int32 GetIndex() const { return RowIndex; }

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void Select();

	TDelegate<void(UWHArchiveTabViewModel*)> OnSelectRequested;

protected:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText Label;

	/** "17/36". 통계·시드는 빈 글 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText CountText;

	/** 아직 확인 안 한 새 칸이 있음 (금색 점) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility NewVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility SelectedVisibility = ESlateVisibility::Collapsed;

	/** 위에 구분선 (도감 탭과 통계·시드 사이) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility DividerVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FSlateColor LabelColor;

private:
	int32 RowIndex = 0;
};

/** 도감 칸 한 개를 채울 값 */
struct FWHArchiveCellData
{
	FName Id;
	UTexture2D* Icon = nullptr;
	bool bLocked = true;
	bool bNew = false;
	/** "I" / "II" / "III". 빈 글이면 숨김 */
	FText TierText;
	/** 등급 띠 (유물). bShowRarity가 꺼져 있으면 숨김 */
	bool bShowRarity = false;
	FLinearColor RarityColor = FLinearColor::White;
	/** 몬스터 칸 아래 이름 */
	FText Name;
	bool bBoss = false;
	/** 단계 줄에서 앞 칸과 잇는 화살표 */
	bool bArrow = false;
};

/** 도감 칸 (증강·유물 네모 칸, 몬스터 마름모 칸) */
UCLASS()
class PROJECTWH_API UWHArchiveCellViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void Set(const FWHArchiveCellData& Data);
	void SetSelected(bool bInSelected);
	FName GetId() const { return Id; }
	bool IsLocked() const { return bLocked; }
	bool IsNew() const { return bNew; }

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void Select();

	TDelegate<void(UWHArchiveCellViewModel*)> OnSelectRequested;

protected:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FSlateBrush IconBrush;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility IconVisibility = ESlateVisibility::Collapsed;

	/** 잠기면 검은 실루엣 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FLinearColor IconColor = FLinearColor::White;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility LockVisibility = ESlateVisibility::Collapsed;

	/** 처음 얻고 아직 확인 안 함 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility NewVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText TierText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility TierVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FLinearColor RarityColor = FLinearColor::White;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility RarityVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText Name;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FSlateColor NameColor;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility BossVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility ArrowVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility SelectedVisibility = ESlateVisibility::Collapsed;

private:
	FName Id;
	bool bLocked = true;
	bool bNew = false;
};

/** 도감 구역 (제목 + 작은 제목 + 칸 목록). 증강은 단계 줄·융합 마법, 몬스터는 일반·보스, 유물은 제목 없는 한 구역 */
UCLASS()
class PROJECTWH_API UWHArchiveSectionViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	/** Title이 비면 제목 줄을, Sub가 비면 작은 제목을 숨긴다. 몬스터 구역이면 bMonster (마름모 칸 목록에 넣는다) */
	void Set(const FText& InTitle, const FText& InCount, const FText& InSub, const TArray<UWHArchiveCellViewModel*>& InCells, bool bMonster);

protected:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText Title;

	/** 제목 옆 "5 / 6" (몬스터) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText CountText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility TitleVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText SubText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility SubVisibility = ESlateVisibility::Collapsed;

	/** 네모 칸 (증강·유물) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHArchiveCellViewModel>> Cells;

	/** 마름모 칸 (몬스터) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHArchiveCellViewModel>> MonsterCells;
};

/** 이름 / 값 한 줄. 통계 표(누적 + 한 판 최고), 오른쪽 상세 기록, 통계 탭 맨 위 큰 숫자(값 + 단위)가 같이 쓴다 */
UCLASS()
class PROJECTWH_API UWHArchiveStatRowViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	/** InSecond가 비면 두 번째 칸을 숨긴다 */
	void Set(const FText& InLabel, const FText& InValue, const FText& InSecond = FText::GetEmpty());

protected:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText Label;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText ValueText;

	/** 한 판 최고 / 단위 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText SecondText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility SecondVisibility = ESlateVisibility::Collapsed;
};

/** 통계 표 하나 (전투 / 생존 / 탐험·수집 / 인원별) */
UCLASS()
class PROJECTWH_API UWHArchiveStatGroupViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void Set(const FText& InTitle, const FText& InFirstColumn, const FText& InSecondColumn, const TArray<UWHArchiveStatRowViewModel*>& InRows);

protected:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText Title;

	/** 열 제목 ("누적", "한 판 최고") */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText FirstColumnText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText SecondColumnText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHArchiveStatRowViewModel>> Rows;
};

/** 오른쪽 위 거르기 버튼 (유물 등급 / 업적 달성 여부) */
UCLASS()
class PROJECTWH_API UWHArchiveFilterViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void Init(int32 InIndex, const FText& InLabel);
	void SetSelected(bool bInSelected);
	int32 GetIndex() const { return RowIndex; }

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void Select();

	TDelegate<void(UWHArchiveFilterViewModel*)> OnSelectRequested;

protected:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText Label;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility SelectedVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FSlateColor LabelColor;

private:
	int32 RowIndex = 0;
};

/** 업적 카드 한 장을 채울 값 */
struct FWHArchiveAchievementData
{
	UTexture2D* Icon = nullptr;
	bool bDone = false;
	bool bHidden = false;
	bool bNew = false;
	FText Name;
	FText Description;
	FText DateText;
	/** 진행 막대 (미달성 + 셀 수 있는 조건). bHasProgress가 꺼져 있으면 숨김 */
	bool bHasProgress = false;
	FText ProgressLabel;
	float ProgressPercent = 0.f;
	FText ProgressText;
};

/** 업적 카드 */
UCLASS()
class PROJECTWH_API UWHArchiveAchievementViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void Set(const FWHArchiveAchievementData& Data);
	bool IsDone() const { return bDone; }

protected:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FSlateBrush IconBrush;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility IconVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FLinearColor IconColor = FLinearColor::White;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility LockVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText Name;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText Description;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FSlateColor DescriptionColor;

	/** "2026.12.07 달성" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText DateText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility DateVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility ProgressVisibility = ESlateVisibility::Collapsed;

	/** "누적" / "최고 기록" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText ProgressLabel;

	/** 0~1 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float ProgressPercent = 0.f;

	/** "412 / 1,000" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText ProgressText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility NewVisibility = ESlateVisibility::Collapsed;

private:
	bool bDone = false;
};

/** 시드 탭의 지난 판 한 줄 */
UCLASS()
class PROJECTWH_API UWHArchiveRunViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void Set(int32 InIndex, const FText& InOutcome, const FLinearColor& InOutcomeColor, const FText& InAgo, const FText& InDate,
		const FText& InSeed, const FText& InSummary, bool bCustomSeed);
	void SetSelected(bool bInSelected);
	int32 GetIndex() const { return RowIndex; }

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void Select();

	TDelegate<void(UWHArchiveRunViewModel*)> OnSelectRequested;

protected:
	/** 클리어 / 전멸 / 이탈 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText OutcomeText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FSlateColor OutcomeColor;

	/** 결과 칸 테두리 (글과 같은 색) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FLinearColor OutcomeFrameColor = FLinearColor::White;

	/** "가장 최근" / "2판 전" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText AgoText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText DateText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText SeedText;

	/** "별마법 · 1인 · 4층 도달 · 41:08" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText SummaryText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility CustomSeedVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility SelectedVisibility = ESlateVisibility::Collapsed;

private:
	int32 RowIndex = 0;
};

/** 시드 탭 오른쪽 층 지도 한 줄 */
UCLASS()
class PROJECTWH_API UWHArchiveFloorViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void Set(const FWHFloorMapStruct& InMap);

protected:
	/** "1층" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText FloorText;

	/** 지도 위젯(UWHRecordFloorMapWidget.SetFloorMap)에 넣는다 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FWHFloorMapStruct Map;
};
