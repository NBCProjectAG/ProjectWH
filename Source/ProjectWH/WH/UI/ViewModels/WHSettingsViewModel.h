#pragma once

#include "CoreMinimal.h"
#include "WHScreenViewModelBase.h"
#include "Components/SlateWrapperTypes.h"
#include "GenericPlatform/GenericWindow.h"
#include "InputCoreTypes.h"
#include "WHSettingsViewModel.generated.h"

class UWHInputUserSettings;
class UWHKeyBindingRowViewModel;

DECLARE_DELEGATE_OneParam(FWHOnKeyBindingRowEvent, UWHKeyBindingRowViewModel* /*Row*/);

/** 키 설정 탭의 한 줄 (WBP_WHKeyBindingRow). 분류가 바뀌는 첫 줄은 위에 분류 이름을 같이 보인다 */
UCLASS()
class PROJECTWH_API UWHKeyBindingRowViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void Init(FName InMappingName, const FText& InDisplayName, const FText& InCategory, bool bShowCategory);
	void SetKeyText(const FText& InKeyText);
	void SetWaiting(bool bInWaiting);
	FName GetMappingName() const { return MappingName; }
	bool IsKeyButtonHovered() const { return bKeyButtonHovered; }

	/** 키 버튼 클릭: 다음 키 입력을 받는다 (대기 중이면 취소) */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void ClickKey();

	/** 대기 중 좌클릭이 이 버튼 위면 "다시 클릭 = 취소", 아니면 좌클릭을 새 키로 쓴다 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void HoverKey();

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void UnhoverKey();

	FWHOnKeyBindingRowEvent OnKeyClicked;

protected:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText DisplayName;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText CategoryText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility CategoryVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText KeyText;

	/** 지금 키 글자 (대기 중엔 숨김) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility KeyVisibility = ESlateVisibility::HitTestInvisible;

	/** "키를 누르세요" + 강조 테두리 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility WaitingVisibility = ESlateVisibility::Collapsed;

private:
	FName MappingName;
	bool bKeyButtonHovered = false;
};

/**
 * 설정 화면 (전역 이름 "Settings"). 메인 화면 "게임 설정" 등에서 Open으로 연다.
 *  - 탭: 키 설정(키 + 마우스 감도·반전) / 사운드(음량 4개) / 화면(화면 모드·해상도)
 *  - 바꾼 값은 탭을 오가도 남고, 적용을 눌러야 저장된다. 취소·ESC는 버리고 닫는다 (바꾼 게 있으면 확인창).
 *  - 키는 바꾸는 즉시 입력 사용자 설정(메모리)에 들어가고, 취소하면 열 때 키로 되돌린다. 저장은 적용 때.
 *  - 음량도 바를 움직이는 즉시 들리고, 취소하면 열 때 음량으로 되돌린다. 저장은 적용 때.
 *  - 키 입력 대기 중의 다음 키는 UI 매니저의 Slate 입력 전처리기가 HandleCapturedKey로 넘긴다.
 *  - 해상도·화면 모드는 적용 후 확인창에서 N초 안에 유지를 안 누르면 되돌린다.
 */
UCLASS()
class PROJECTWH_API UWHSettingsViewModel : public UWHScreenViewModelBase
{
	GENERATED_BODY()

public:
	/** 취소와 같다 (ESC, 닫기) */
	virtual void Close() override;

	/** 바꾼 값을 묻지 않고 버리고 닫는다 */
	virtual void ForceClose() override;

	/** 지금 저장된 값으로 채우고 연다 */
	void Open();

	bool IsWaitingForKey() const { return WaitingRow != nullptr; }

	/** 키 입력 대기 중의 키·마우스 버튼. 먹었으면 true */
	bool HandleCapturedKey(const FKey& Key);

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void SelectKeysTab();

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void SelectSoundTab();

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void SelectVideoTab();

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void Apply();

	/** 바꾼 값을 버리고 닫는다 (바꾼 게 있으면 확인창) */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void Cancel();

	/** 지금 탭만 기본값으로 (저장은 적용 때) */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void ResetTab();

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void SetLookSensitivity(float Value);

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void InvertLookXOn();

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void InvertLookXOff();

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void InvertLookYOn();

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void InvertLookYOff();

	/** 0 ~ 100 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void SetMasterVolume(float Value);

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void SetMusicVolume(float Value);

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void SetSFXVolume(float Value);

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void SetUIVolume(float Value);

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void PickWindowMode(int32 Index);

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void PickResolution(int32 Index);

protected:
	// --- 탭 ---
	/** 0 키 설정 / 1 사운드 / 2 화면 (WidgetSwitcher) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	int32 TabIndex = 0;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility KeysTabSelectedVisibility = ESlateVisibility::HitTestInvisible;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility KeysTabNormalVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility SoundTabSelectedVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility SoundTabNormalVisibility = ESlateVisibility::HitTestInvisible;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility VideoTabSelectedVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility VideoTabNormalVisibility = ESlateVisibility::HitTestInvisible;

	// --- 아래 버튼 ---
	/** 바꾼 값이 있을 때만 적용 버튼이 켜진다 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bCanApply = false;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float ApplyOpacity = 1.0f;

	// --- 키 설정 ---
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<TObjectPtr<UWHKeyBindingRowViewModel>> KeyRows;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float LookSensitivity = 1.0f;

	/** "1.00" */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText LookSensitivityText;

	/** 슬라이더 막대의 채운 비율 0~1 (아래 ProgressBar) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float LookSensitivityFill = 0.0f;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float LookSensitivityMin = 0.1f;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float LookSensitivityMax = 3.0f;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float LookSensitivityStep = 0.05f;

	/** 반전 두 칸 버튼의 선택 모양 (켜기/끄기 칸마다 선택·기본) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility InvertXOnSelectedVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility InvertXOnNormalVisibility = ESlateVisibility::HitTestInvisible;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility InvertXOffSelectedVisibility = ESlateVisibility::HitTestInvisible;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility InvertXOffNormalVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility InvertYOnSelectedVisibility = ESlateVisibility::HitTestInvisible;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility InvertYOnNormalVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility InvertYOffSelectedVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility InvertYOffNormalVisibility = ESlateVisibility::HitTestInvisible;

	// --- 사운드 (0 ~ 100) ---
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float MasterVolume = 100.0f;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText MasterVolumeText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float MasterVolumeFill = 1.0f;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float MusicVolume = 100.0f;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText MusicVolumeText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float MusicVolumeFill = 1.0f;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float SFXVolume = 100.0f;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText SFXVolumeText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float SFXVolumeFill = 1.0f;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float UIVolume = 100.0f;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText UIVolumeText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float UIVolumeFill = 1.0f;

	// --- 화면 ---
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<FString> WindowModeOptions;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	int32 WindowModeIndex = 0;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TArray<FString> ResolutionOptions;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	int32 ResolutionIndex = 0;

	/** 테두리 없는 창모드는 엔진이 항상 모니터 해상도를 쓰므로 해상도 선택을 막는다 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bCanPickResolution = true;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float ResolutionOpacity = 1.0f;

private:
	/** 적용 전/후를 비교하는 값 묶음 (키는 따로) */
	struct FValues
	{
		float LookSensitivity = 1.0f;
		bool bInvertLookX = false;
		bool bInvertLookY = true;
		float Volumes[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		EWindowMode::Type WindowMode = EWindowMode::WindowedFullscreen;
		FIntPoint Resolution = FIntPoint::ZeroValue;
	};

	UWHInputUserSettings* GetInputSettings() const;
	void BuildKeyRows();
	FKey GetCurrentKey(FName MappingName) const;
	FText GetKeyDisplayText(const FKey& Key) const;
	void RefreshKeyTexts();
	void HandleKeyRowClicked(UWHKeyBindingRowViewModel* Row);
	void StopWaiting();
	void RevertKeys();
	void BuildResolutionOptions();

	void SetTab(int32 InTabIndex);
	void SetVolume(int32 Channel, float Value);
	/** 음량을 저장하지 않고 바로 들리게 한다 (게임 사용자 설정 메모리 + 믹스) */
	void PlayVolumes(const FValues& Values) const;
	void SetInvertLookX(bool bInvert);
	void SetInvertLookY(bool bInvert);
	void RefreshValues();
	void RefreshDirty();
	bool IsDirty() const;
	bool IsVideoChanged() const;

	void ConfirmVideo();
	void RevertVideo();
	void DiscardAndClose();

	FValues Saved;
	FValues Pending;
	TMap<FName, FKey> SavedKeys;
	TArray<FIntPoint> Resolutions;

	UPROPERTY(Transient)
	TObjectPtr<UWHKeyBindingRowViewModel> WaitingRow;
};
