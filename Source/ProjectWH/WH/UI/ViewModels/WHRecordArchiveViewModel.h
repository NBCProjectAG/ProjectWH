#pragma once

#include "CoreMinimal.h"
#include "WHScreenViewModelBase.h"
#include "Components/SlateWrapperTypes.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateColor.h"
#include "WH/Record/WHRecordTypes.h"
#include "WHRecordArchiveViewModel.generated.h"

class UTexture2D;
class UWHArchiveAchievementViewModel;
class UWHArchiveCellViewModel;
class UWHArchiveFilterViewModel;
class UWHArchiveFloorViewModel;
class UWHArchiveRunViewModel;
class UWHArchiveSectionViewModel;
class UWHArchiveStatGroupViewModel;
class UWHArchiveStatRowViewModel;
class UWHArchiveTabViewModel;
class UWHRecordSubsystem;

/** 기록 보관소 탭 (왼쪽 위에서부터) */
UENUM()
enum class EWHArchiveTabType : uint8
{
	Augment,
	Relic,
	Monster,
	Achievement,
	Stats,
	Seed
};

/**
 * 기록 보관소 (전역 이름 "RecordArchive"). 메인 화면과 ESC 메뉴의 "기록 보관소"가 Open으로 연다.
 * 탭: 증강 / 유물 / 몬스터 / 업적 (도감) · 통계 · 시드. 값은 UWHRecordSubsystem(로컬 세이브)과 도감 표에서 읽는다.
 * 처음 얻고 아직 확인 안 한 칸은 NEW. 그 탭을 떠나거나 창을 닫으면 확인한 것으로 저장한다 (다음부터 NEW 없음).
 * 본문 전환: ContentIndex 0 = 도감(구역 목록 + 오른쪽 상세), 1 = 업적, 2 = 통계, 3 = 시드.
 */
UCLASS()
class PROJECTWH_API UWHRecordArchiveViewModel : public UWHScreenViewModelBase
{
	GENERATED_BODY()

public:
	/** 연다 (기록을 새로 읽는다). 처음 탭 = 새 칸이 있는 첫 도감 탭, 없으면 증강 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void Open();

	virtual void Close() override;

	/** 시드 탭: 고른 판의 시드를 클립보드로 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void CopySeed();

protected:
	// --- 탭 / 머리 / 발밑 ---

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHArchiveTabViewModel>> Tabs;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	int32 ContentIndex = 0;

	/** 도감·업적 탭 머리 (큰 숫자 + 진행 막대). 통계·시드는 숨김 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility HeaderVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText UnlockedText;

	/** "/ 36" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText TotalText;

	/** "유물 도감 47%" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText ProgressLabel;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float ProgressPercent = 0.f;

	/** 오른쪽 위 거르기 (유물 등급, 업적 달성 여부). 없는 탭은 빈 목록 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHArchiveFilterViewModel>> Filters;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility FilterVisibility = ESlateVisibility::Collapsed;

	/** 왼쪽 아래 안내 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText HintText;

	// --- 도감 (증강 / 유물 / 몬스터) ---

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHArchiveSectionViewModel>> Sections;

	/** 오른쪽 상세 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FSlateBrush DetailIconBrush;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility DetailIconVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FLinearColor DetailIconColor = FLinearColor::White;

	/** 큰 그림 칸 테두리 (유물 = 등급색, 보스 = 보스색, 그 외 금색) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FLinearColor DetailFrameColor = FLinearColor::White;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility DetailLockVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText DetailName;

	/** "전설 유물" / "융합 마법 · 필요: ..." / "보스" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText DetailKind;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FSlateColor DetailKindColor;

	/** 효과 / 설명. 잠긴 칸은 얻는 방법 안내 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText DetailEffect;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FSlateColor DetailEffectColor;

	/** 유물 이야기 (기울임) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText DetailFlavor;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility DetailFlavorVisibility = ESlateVisibility::Collapsed;

	/** 고른 횟수 / 처음 얻은 날 ... */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHArchiveStatRowViewModel>> DetailStats;

	// --- 업적 ---

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHArchiveAchievementViewModel>> Achievements;

	// --- 통계 ---

	/** 맨 위 큰 숫자 (이름 / 값 / 단위) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHArchiveStatRowViewModel>> Highlights;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FSlateBrush MostPickedIconBrush;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility MostPickedIconVisibility = ESlateVisibility::Collapsed;

	/** "스타 버스트" (없으면 "아직 없음") */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText MostPickedName;

	/** "9회" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText MostPickedCount;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FSlateBrush KilledByIconBrush;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility KilledByIconVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText KilledByName;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText KilledByCount;

	/** 왼쪽 열 표 (전투) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHArchiveStatGroupViewModel>> LeftStatGroups;

	/** 오른쪽 열 표 (생존 / 탐험·수집 / 인원별) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHArchiveStatGroupViewModel>> RightStatGroups;

	// --- 시드 ---

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHArchiveRunViewModel>> Runs;

	/** 기록된 판이 없을 때 안내 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility NoRunsVisibility = ESlateVisibility::Collapsed;

	/** 오른쪽 상세 (판이 있을 때만) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility RunDetailVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText SelectedSeedText;

	/** 시드 복사 버튼 글 ("시드 복사" → "복사함") */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText CopyLabel;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHArchiveFloorViewModel>> Floors;

private:
	void BuildTabs();
	void RefreshTabProgress();
	void SelectTab(EWHArchiveTabType Tab);
	void HandleTabSelected(UWHArchiveTabViewModel* Tab);
	void HandleFilterSelected(UWHArchiveFilterViewModel* Filter);
	void HandleCellSelected(UWHArchiveCellViewModel* Cell);
	void HandleRunSelected(UWHArchiveRunViewModel* Run);

	/** 이 탭의 도감 종류. 통계·시드면 false */
	static bool GetCollectionType(EWHArchiveTabType Tab, EWHCollectionType& OutType);

	void SetHeader(EWHCollectionType Type, const FText& LabelFormat);
	void SetFilters(const TArray<FText>& Labels);

	void BuildAugments();
	void BuildRelics();
	void BuildMonsters();
	void BuildAchievements();
	void BuildStats();
	void BuildRuns();
	void SelectRun(int32 Index);

	void ShowAugmentDetail(FName Id);
	void ShowRelicDetail(FName Id);
	void ShowMonsterDetail(FName Id);
	void SetDetail(UTexture2D* Icon, bool bLocked, const FLinearColor& FrameColor, const FText& Name, const FText& Kind, const FLinearColor& KindColor,
		const FText& Effect, bool bEffectDim, const FText& Flavor, const TArray<TPair<FText, FText>>& Stats);

	UWHArchiveCellViewModel* MakeCell(const struct FWHArchiveCellData& Data);
	/** 처음 보여 줄 칸: 새 칸 → 얻은 칸 → 첫 칸 */
	void SelectFirstCell();
	void SetSections(const TArray<UWHArchiveSectionViewModel*>& NewSections);

	UTexture2D* LoadIcon(const TSoftObjectPtr<UTexture2D>& Icon);
	UWHRecordSubsystem* GetRecords() const;

	EWHArchiveTabType CurrentTab = EWHArchiveTabType::Augment;
	int32 CurrentFilter = 0;
	int32 SelectedRun = 0;

	/** 이번에 연 동안 들른 도감 탭 (닫을 때 확인 처리) */
	TSet<EWHCollectionType> VisitedCollections;

	/** 지금 보이는 도감 칸 (상세·선택 표시) */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UWHArchiveCellViewModel>> CurrentCells;

	/** 열 때 올린 아이콘 (창이 떠 있는 동안 쥐고 있는다) */
	UPROPERTY(Transient)
	TMap<FSoftObjectPath, TObjectPtr<UTexture2D>> LoadedIcons;
};
