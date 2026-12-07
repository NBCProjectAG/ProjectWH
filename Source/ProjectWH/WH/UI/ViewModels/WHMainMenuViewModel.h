#pragma once

#include "CoreMinimal.h"
#include "WHViewModelBase.h"
#include "Components/SlateWrapperTypes.h"
#include "WH/UI/Core/WHUISettings.h"
#include "WHMainMenuViewModel.generated.h"

class UWHMainMenuItemViewModel;
class UWHSettingsViewModel;
class UWHRecordArchiveViewModel;

DECLARE_DELEGATE_OneParam(FWHOnMainMenuItemEvent, UWHMainMenuItemViewModel* /*Item*/);

/** 메인 메뉴 한 줄 (WBP_WHMainMenuItem). 글자·순서·활성은 WH UI 설정 Main Menu Items */
UCLASS()
class PROJECTWH_API UWHMainMenuItemViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void Init(const FWHMainMenuItemSettingsStruct& InSettings, float DisabledOpacity);
	void SetSelected(bool bInSelected);
	EWHMainMenuActionType GetAction() const { return Action; }
	bool IsEnabled() const { return bEnabled; }

	/** 마우스를 올리거나 키보드 포커스가 왔을 때 (UWHMenuItemButton.OnFocused) */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void Select();

	/** 클릭·Enter */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void Click();

	FWHOnMainMenuItemEvent OnSelectRequested;
	FWHOnMainMenuItemEvent OnClicked;

protected:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText Label;

	/** 끄면 버튼이 꺼져 선택·클릭이 안 된다 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bEnabled = true;

	/** 비활성 줄은 흐리게 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float Opacity = 1.0f;

	/** 선택 표시 (UWHMenuItemButton.SetFocusWhenSelected) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bSelected = false;

	/** 선택 모양(큰 마름모·밝은 글자·빛나는 밑줄) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility SelectedVisibility = ESlateVisibility::Collapsed;

	/** 기본 모양 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility NormalVisibility = ESlateVisibility::HitTestInvisible;

private:
	EWHMainMenuActionType Action = EWHMainMenuActionType::StartGame;
};

/**
 * 메인 화면 (전역 이름 "MainMenu"). L_MainMenu에서 프론트엔드 단계가 MainMenu일 때 UI 매니저가 WBP_WHMainMenu를 띄운다.
 * 줄은 WH UI 설정 Main Menu Items에서 만들고, 늘 하나만 선택돼 있다 (처음엔 첫 활성 줄).
 */
UCLASS()
class PROJECTWH_API UWHMainMenuViewModel : public UWHViewModelBase
{
	GENERATED_BODY()

public:
	virtual void Bind(APlayerController* InController) override;

	/** "게임 설정"이 여는 설정 화면 (UI 매니저가 만들 때 넣는다) */
	void SetSettingsViewModel(UWHSettingsViewModel* InSettings);

	/** "기록 보관소"가 여는 창 (UI 매니저가 만들 때 넣는다) */
	void SetRecordArchiveViewModel(UWHRecordArchiveViewModel* InArchive);

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void StartGame();

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void OpenSettings();

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void OpenRecordArchive();

	/** 크레딧 화면은 아직 없다 (설정에서 꺼 둠) */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void OpenCredits();

	/** 확인창 → 확인하면 게임 종료 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void RequestQuit();

protected:
	/** 메뉴 줄 (패널 Set Items) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHMainMenuItemViewModel>> Items;

	/** 오른쪽 아래 버전 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText VersionText;

private:
	void RebuildItems();
	void HandleSelectRequested(UWHMainMenuItemViewModel* Item);
	void HandleItemClicked(UWHMainMenuItemViewModel* Item);

	TWeakObjectPtr<UWHSettingsViewModel> SettingsViewModel;
	TWeakObjectPtr<UWHRecordArchiveViewModel> RecordArchiveViewModel;
};
