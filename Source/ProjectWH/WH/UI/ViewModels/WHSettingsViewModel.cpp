#include "WHSettingsViewModel.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "InputMappingContext.h"
#include "Kismet/KismetSystemLibrary.h"
#include "UserSettings/EnhancedInputUserSettings.h"
#include "WH/Core/WHGameUserSettings.h"
#include "WH/Input/WHInputUserSettings.h"
#include "WH/UI/Core/WHUIManagerSubsystem.h"
#include "WH/UI/Core/WHUISettings.h"
#include "WH/UI/Widgets/WHConfirmPromptWidget.h"

#define LOCTEXT_NAMESPACE "WHSettings"

namespace
{
	ESlateVisibility Shown(bool bShown)
	{
		return bShown ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	}

	// 화면 모드 드롭다운 순서
	const EWindowMode::Type WindowModes[] = { EWindowMode::Fullscreen, EWindowMode::WindowedFullscreen, EWindowMode::Windowed };

	FText FormatDecimal(float Value, int32 Digits)
	{
		FNumberFormattingOptions Options;
		Options.MinimumFractionalDigits = Digits;
		Options.MaximumFractionalDigits = Digits;
		return FText::AsNumber(Value, &Options);
	}
}

// ---------------------------------------------------------------- 키 줄

void UWHKeyBindingRowViewModel::Init(FName InMappingName, const FText& InDisplayName, const FText& InCategory, bool bShowCategory)
{
	MappingName = InMappingName;
	UE_MVVM_SET_PROPERTY_VALUE(DisplayName, InDisplayName);
	UE_MVVM_SET_PROPERTY_VALUE(CategoryText, InCategory);
	UE_MVVM_SET_PROPERTY_VALUE(CategoryVisibility, Shown(bShowCategory));
}

void UWHKeyBindingRowViewModel::SetKeyText(const FText& InKeyText)
{
	UE_MVVM_SET_PROPERTY_VALUE(KeyText, InKeyText);
}

void UWHKeyBindingRowViewModel::SetWaiting(bool bInWaiting)
{
	UE_MVVM_SET_PROPERTY_VALUE(KeyVisibility, Shown(!bInWaiting));
	UE_MVVM_SET_PROPERTY_VALUE(WaitingVisibility, Shown(bInWaiting));
}

void UWHKeyBindingRowViewModel::ClickKey()
{
	OnKeyClicked.ExecuteIfBound(this);
}

void UWHKeyBindingRowViewModel::HoverKey()
{
	bKeyButtonHovered = true;
}

void UWHKeyBindingRowViewModel::UnhoverKey()
{
	bKeyButtonHovered = false;
}

// ---------------------------------------------------------------- 열기·닫기

void UWHSettingsViewModel::Open()
{
	if (bVisible)
	{
		return;
	}

	const FWHSettingsScreenSettingsStruct& Settings = GetDefault<UWHUISettings>()->SettingsScreen;
	UE_MVVM_SET_PROPERTY_VALUE(LookSensitivityMin, Settings.LookSensitivityMin);
	UE_MVVM_SET_PROPERTY_VALUE(LookSensitivityMax, Settings.LookSensitivityMax);
	UE_MVVM_SET_PROPERTY_VALUE(LookSensitivityStep, Settings.LookSensitivityStep);

	TArray<FString> ModeOptions = {
		LOCTEXT("Fullscreen", "전체 화면").ToString(),
		LOCTEXT("WindowedFullscreen", "테두리 없는 창").ToString(),
		LOCTEXT("Windowed", "창 모드").ToString() };
	UE_MVVM_SET_PROPERTY_VALUE(WindowModeOptions, ModeOptions);

	// 저장된 값
	Saved = FValues();
	if (const UWHInputUserSettings* InputSettings = GetInputSettings())
	{
		Saved.LookSensitivity = InputSettings->LookSensitivity;
		Saved.bInvertLookX = InputSettings->bInvertLookX;
		Saved.bInvertLookY = InputSettings->bInvertLookY;
	}
	if (const UWHGameUserSettings* UserSettings = UWHGameUserSettings::Get())
	{
		for (int32 Channel = 0; Channel < static_cast<int32>(UE_ARRAY_COUNT(Saved.Volumes)); ++Channel)
		{
			Saved.Volumes[Channel] = UserSettings->GetVolume(static_cast<EWHVolumeChannelType>(Channel));
		}
		Saved.WindowMode = UserSettings->GetFullscreenMode();
		Saved.Resolution = UserSettings->GetScreenResolution();
	}
	Pending = Saved;

	BuildKeyRows();
	BuildResolutionOptions();
	SetTab(0);
	RefreshValues();
	SetVisible(true);
}

void UWHSettingsViewModel::Close()
{
	Cancel();
}

void UWHSettingsViewModel::ForceClose()
{
	if (bVisible)
	{
		StopWaiting();
		RevertKeys();
		PlayVolumes(Saved);
		Super::Close();
	}
}

void UWHSettingsViewModel::Cancel()
{
	if (!bVisible)
	{
		return;
	}
	StopWaiting();

	if (!IsDirty())
	{
		Super::Close();
		return;
	}

	APlayerController* PC = GetController();
	UWHUIManagerSubsystem* UIManager = PC ? ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(PC->GetLocalPlayer()) : nullptr;
	if (!UIManager)
	{
		DiscardAndClose();
		return;
	}

	FWHConfirmPromptArgs Args;
	Args.Message = LOCTEXT("DiscardMessage", "바꾼 설정을 버릴까요?");
	Args.ConfirmLabel = LOCTEXT("DiscardConfirm", "버리기");
	Args.CancelLabel = LOCTEXT("DiscardCancel", "취소");
	Args.OnConfirm = [WeakThis = TWeakObjectPtr<ThisClass>(this)]()
	{
		if (ThisClass* Self = WeakThis.Get())
		{
			Self->DiscardAndClose();
		}
	};
	UIManager->ShowConfirmPrompt(MoveTemp(Args));
}

void UWHSettingsViewModel::DiscardAndClose()
{
	RevertKeys();
	Pending = Saved;
	PlayVolumes(Saved);
	Super::Close();
}

// ---------------------------------------------------------------- 탭·적용

void UWHSettingsViewModel::SelectKeysTab()
{
	SetTab(0);
}

void UWHSettingsViewModel::SelectSoundTab()
{
	SetTab(1);
}

void UWHSettingsViewModel::SelectVideoTab()
{
	SetTab(2);
}

void UWHSettingsViewModel::SetTab(int32 InTabIndex)
{
	StopWaiting();
	UE_MVVM_SET_PROPERTY_VALUE(TabIndex, InTabIndex);
	UE_MVVM_SET_PROPERTY_VALUE(KeysTabSelectedVisibility, Shown(InTabIndex == 0));
	UE_MVVM_SET_PROPERTY_VALUE(KeysTabNormalVisibility, Shown(InTabIndex != 0));
	UE_MVVM_SET_PROPERTY_VALUE(SoundTabSelectedVisibility, Shown(InTabIndex == 1));
	UE_MVVM_SET_PROPERTY_VALUE(SoundTabNormalVisibility, Shown(InTabIndex != 1));
	UE_MVVM_SET_PROPERTY_VALUE(VideoTabSelectedVisibility, Shown(InTabIndex == 2));
	UE_MVVM_SET_PROPERTY_VALUE(VideoTabNormalVisibility, Shown(InTabIndex != 2));
}

void UWHSettingsViewModel::Apply()
{
	StopWaiting();
	if (!IsDirty())
	{
		return;
	}

	if (UWHInputUserSettings* InputSettings = GetInputSettings())
	{
		InputSettings->LookSensitivity = Pending.LookSensitivity;
		InputSettings->bInvertLookX = Pending.bInvertLookX;
		InputSettings->bInvertLookY = Pending.bInvertLookY;
		InputSettings->SaveSettings();
	}
	SavedKeys.Reset();
	for (const UWHKeyBindingRowViewModel* Row : KeyRows)
	{
		SavedKeys.Add(Row->GetMappingName(), GetCurrentKey(Row->GetMappingName()));
	}

	Saved.LookSensitivity = Pending.LookSensitivity;
	Saved.bInvertLookX = Pending.bInvertLookX;
	Saved.bInvertLookY = Pending.bInvertLookY;

	UWHGameUserSettings* UserSettings = UWHGameUserSettings::Get();
	if (UserSettings)
	{
		for (int32 Channel = 0; Channel < static_cast<int32>(UE_ARRAY_COUNT(Pending.Volumes)); ++Channel)
		{
			UserSettings->SetVolume(static_cast<EWHVolumeChannelType>(Channel), Pending.Volumes[Channel]);
			Saved.Volumes[Channel] = Pending.Volumes[Channel];
		}
		UserSettings->ApplyAudioVolumes(GetController());
		// 화면을 바꾸기 전에 저장한다: 해상도·화면 모드는 확인을 누른 뒤에야 저장된다
		UserSettings->SaveSettings();
	}

	if (!IsVideoChanged() || !UserSettings)
	{
		RefreshValues();
		return;
	}

	UserSettings->SetFullscreenMode(Pending.WindowMode);
	UserSettings->SetScreenResolution(Pending.Resolution);
	UserSettings->ApplyResolutionSettings(false);
	RefreshValues();

	APlayerController* PC = GetController();
	UWHUIManagerSubsystem* UIManager = PC ? ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(PC->GetLocalPlayer()) : nullptr;
	if (!UIManager)
	{
		ConfirmVideo();
		return;
	}

	FWHConfirmPromptArgs Args;
	Args.Message = LOCTEXT("KeepVideoMessage", "이 설정을 유지할까요? ({0}초 후 되돌림)");
	Args.ConfirmLabel = LOCTEXT("KeepVideoConfirm", "유지");
	Args.CancelLabel = LOCTEXT("KeepVideoCancel", "되돌리기");
	Args.AutoCancelSeconds = GetDefault<UWHUISettings>()->SettingsScreen.VideoConfirmSeconds;
	Args.OnConfirm = [WeakThis = TWeakObjectPtr<ThisClass>(this)]()
	{
		if (ThisClass* Self = WeakThis.Get())
		{
			Self->ConfirmVideo();
		}
	};
	Args.OnCancel = [WeakThis = TWeakObjectPtr<ThisClass>(this)]()
	{
		if (ThisClass* Self = WeakThis.Get())
		{
			Self->RevertVideo();
		}
	};
	UIManager->ShowConfirmPrompt(MoveTemp(Args));
}

void UWHSettingsViewModel::ConfirmVideo()
{
	if (UWHGameUserSettings* UserSettings = UWHGameUserSettings::Get())
	{
		UserSettings->ConfirmVideoMode();
		UserSettings->SaveSettings();
		Saved.WindowMode = UserSettings->GetFullscreenMode();
		Saved.Resolution = UserSettings->GetScreenResolution();
	}
	Pending.WindowMode = Saved.WindowMode;
	Pending.Resolution = Saved.Resolution;
	RefreshValues();
}

void UWHSettingsViewModel::RevertVideo()
{
	if (UWHGameUserSettings* UserSettings = UWHGameUserSettings::Get())
	{
		// 엔진의 마지막 확인값은 비어 있거나 오래된 값일 수 있어 적용 직전 값으로 되돌린다
		UserSettings->SetFullscreenMode(Saved.WindowMode);
		UserSettings->SetScreenResolution(Saved.Resolution);
		UserSettings->ApplyResolutionSettings(false);
		Saved.WindowMode = UserSettings->GetFullscreenMode();
		Saved.Resolution = UserSettings->GetScreenResolution();
	}
	Pending.WindowMode = Saved.WindowMode;
	Pending.Resolution = Saved.Resolution;
	BuildResolutionOptions();
	RefreshValues();
}

void UWHSettingsViewModel::ResetTab()
{
	StopWaiting();
	switch (TabIndex)
	{
	case 0:
	{
		if (UWHInputUserSettings* InputSettings = GetInputSettings())
		{
			for (const UWHKeyBindingRowViewModel* Row : KeyRows)
			{
				FMapPlayerKeyArgs Args;
				Args.MappingName = Row->GetMappingName();
				FGameplayTagContainer Failure;
				InputSettings->ResetAllPlayerKeysInRow(Args, Failure);
			}
		}
		const UWHInputUserSettings* Defaults = GetDefault<UWHInputUserSettings>();
		Pending.LookSensitivity = Defaults->LookSensitivity;
		Pending.bInvertLookX = Defaults->bInvertLookX;
		Pending.bInvertLookY = Defaults->bInvertLookY;
		RefreshKeyTexts();
		break;
	}
	case 1:
		for (int32 Channel = 0; Channel < static_cast<int32>(UE_ARRAY_COUNT(Pending.Volumes)); ++Channel)
		{
			Pending.Volumes[Channel] = GetDefault<UWHGameUserSettings>()->GetVolume(static_cast<EWHVolumeChannelType>(Channel));
		}
		PlayVolumes(Pending);
		break;
	default:
		if (const UWHGameUserSettings* UserSettings = UWHGameUserSettings::Get())
		{
			Pending.WindowMode = UserSettings->GetDefaultWindowMode();
			const FIntPoint DefaultResolution = UserSettings->GetDefaultResolution();
			Pending.Resolution = DefaultResolution.X > 0 && DefaultResolution.Y > 0 ? DefaultResolution : UserSettings->GetDesktopResolution();
		}
		BuildResolutionOptions();
		break;
	}
	RefreshValues();
}

// ---------------------------------------------------------------- 키 설정

UWHInputUserSettings* UWHSettingsViewModel::GetInputSettings() const
{
	const APlayerController* PC = GetController();
	const UEnhancedInputLocalPlayerSubsystem* InputSubsystem = PC ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()) : nullptr;
	return InputSubsystem ? Cast<UWHInputUserSettings>(InputSubsystem->GetUserSettings()) : nullptr;
}

void UWHSettingsViewModel::BuildKeyRows()
{
	TArray<TObjectPtr<UWHKeyBindingRowViewModel>> NewRows;
	SavedKeys.Reset();

	UWHInputUserSettings* InputSettings = GetInputSettings();
	const UInputMappingContext* Context = GetDefault<UWHUISettings>()->SettingsScreen.KeyBindingMappingContext.LoadSynchronous();
	if (!InputSettings || !Context)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHSettings] Key list empty: input user settings %s, KeyBindingMappingContext %s"),
			InputSettings ? TEXT("ok") : TEXT("missing"), Context ? TEXT("ok") : TEXT("not set in WH UI settings"));
		UE_MVVM_SET_PROPERTY_VALUE(KeyRows, NewRows);
		return;
	}

	// 폰이 없는 메인 화면에서도 목록이 나오게 (인게임에선 캐릭터가 이미 등록해 둠)
	if (!InputSettings->IsMappingContextRegistered(Context))
	{
		InputSettings->RegisterInputMappingContext(Context);
	}

	// 바꿀 수 있는 매핑 이름마다 한 줄. 분류끼리 묶고, 분류 순서와 분류 안 순서는 IMC에 처음 나온 순서
	const TArray<TSoftObjectPtr<UInputAction>>& HiddenActions = GetDefault<UWHUISettings>()->SettingsScreen.HiddenKeyBindingActions;
	TSet<FName> Seen;
	TArray<FString> CategoryOrder;
	TArray<TArray<const FEnhancedActionKeyMapping*>> Groups;
	for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
	{
		const FName MappingName = Mapping.GetMappingName();
		if (!Mapping.IsPlayerMappable() || MappingName.IsNone() || Seen.Contains(MappingName)
			|| HiddenActions.ContainsByPredicate([&Mapping](const TSoftObjectPtr<UInputAction>& Hidden) { return Hidden.ToSoftObjectPath() == FSoftObjectPath(Mapping.Action.Get()); }))
		{
			continue;
		}
		Seen.Add(MappingName);

		const FString CategoryKey = Mapping.GetDisplayCategory().ToString();
		int32 GroupIndex = CategoryOrder.IndexOfByKey(CategoryKey);
		if (GroupIndex == INDEX_NONE)
		{
			GroupIndex = CategoryOrder.Add(CategoryKey);
			Groups.AddDefaulted();
		}
		Groups[GroupIndex].Add(&Mapping);
	}

	for (const TArray<const FEnhancedActionKeyMapping*>& Group : Groups)
	{
		for (int32 Index = 0; Index < Group.Num(); ++Index)
		{
			const FEnhancedActionKeyMapping& Mapping = *Group[Index];
			const FName MappingName = Mapping.GetMappingName();
			UWHKeyBindingRowViewModel* Row = NewObject<UWHKeyBindingRowViewModel>(this);
			Row->Init(MappingName, Mapping.GetDisplayName(), Mapping.GetDisplayCategory(), Index == 0);
			Row->OnKeyClicked.BindUObject(this, &ThisClass::HandleKeyRowClicked);
			Row->SetWaiting(false);
			NewRows.Add(Row);
			SavedKeys.Add(MappingName, GetCurrentKey(MappingName));
		}
	}
	UE_MVVM_SET_PROPERTY_VALUE(KeyRows, NewRows);
	RefreshKeyTexts();
}

FKey UWHSettingsViewModel::GetCurrentKey(FName MappingName) const
{
	const UWHInputUserSettings* InputSettings = GetInputSettings();
	const UEnhancedPlayerMappableKeyProfile* Profile = InputSettings ? InputSettings->GetActiveKeyProfile() : nullptr;
	if (!Profile)
	{
		return EKeys::Invalid;
	}
	FMapPlayerKeyArgs Args;
	Args.MappingName = MappingName;
	Args.Slot = EPlayerMappableKeySlot::First;
	const FPlayerKeyMapping* Mapping = Profile->FindKeyMapping(Args);
	return Mapping ? Mapping->GetCurrentKey() : EKeys::Invalid;
}

FText UWHSettingsViewModel::GetKeyDisplayText(const FKey& Key) const
{
	if (!Key.IsValid())
	{
		return LOCTEXT("Unbound", "-");
	}
	if (const FText* Override = GetDefault<UWHUISettings>()->SettingsScreen.KeyDisplayNames.Find(Key))
	{
		return *Override;
	}
	return Key.GetDisplayName(false);
}

void UWHSettingsViewModel::RefreshKeyTexts()
{
	for (UWHKeyBindingRowViewModel* Row : KeyRows)
	{
		Row->SetKeyText(GetKeyDisplayText(GetCurrentKey(Row->GetMappingName())));
	}
	RefreshDirty();
}

void UWHSettingsViewModel::HandleKeyRowClicked(UWHKeyBindingRowViewModel* Row)
{
	// 대기 중인 줄을 다시 누르면 취소
	const bool bWasWaiting = WaitingRow == Row;
	StopWaiting();
	if (!bWasWaiting)
	{
		WaitingRow = Row;
		Row->SetWaiting(true);
	}
}

void UWHSettingsViewModel::StopWaiting()
{
	if (WaitingRow)
	{
		WaitingRow->SetWaiting(false);
		WaitingRow = nullptr;
	}
}

bool UWHSettingsViewModel::HandleCapturedKey(const FKey& Key)
{
	if (!WaitingRow)
	{
		return false;
	}

	// ESC, 또는 대기 중인 버튼을 다시 클릭 = 취소
	if (Key == EKeys::Escape || (Key == EKeys::LeftMouseButton && WaitingRow->IsKeyButtonHovered()))
	{
		StopWaiting();
		return true;
	}

	// 키보드·마우스 키만 받는다 (게임패드는 무시하고 계속 기다림)
	if (Key.IsGamepadKey() || Key.IsTouch() || Key.IsAxis1D() || Key.IsAxis2D() || Key.IsAxis3D())
	{
		return true;
	}

	if (UWHInputUserSettings* InputSettings = GetInputSettings())
	{
		FGameplayTagContainer Failure;
		InputSettings->MapPlayerKeyWithSwap(WaitingRow->GetMappingName(), Key, Failure);
	}
	StopWaiting();
	RefreshKeyTexts();
	return true;
}

void UWHSettingsViewModel::RevertKeys()
{
	UWHInputUserSettings* InputSettings = GetInputSettings();
	if (!InputSettings)
	{
		return;
	}
	for (const TPair<FName, FKey>& SavedKey : SavedKeys)
	{
		if (GetCurrentKey(SavedKey.Key) == SavedKey.Value)
		{
			continue;
		}
		FMapPlayerKeyArgs Args;
		Args.MappingName = SavedKey.Key;
		Args.Slot = EPlayerMappableKeySlot::First;
		FGameplayTagContainer Failure;
		if (SavedKey.Value.IsValid())
		{
			Args.NewKey = SavedKey.Value;
			InputSettings->MapPlayerKey(Args, Failure);
		}
		else
		{
			InputSettings->UnMapPlayerKey(Args, Failure);
		}
	}
	RefreshKeyTexts();
}

// ---------------------------------------------------------------- 값 조절

void UWHSettingsViewModel::SetLookSensitivity(float Value)
{
	const FWHSettingsScreenSettingsStruct& Settings = GetDefault<UWHUISettings>()->SettingsScreen;
	const float Step = FMath::Max(Settings.LookSensitivityStep, KINDA_SMALL_NUMBER);
	const float Snapped = Settings.LookSensitivityMin + FMath::RoundToFloat((Value - Settings.LookSensitivityMin) / Step) * Step;
	Pending.LookSensitivity = FMath::Clamp(Snapped, Settings.LookSensitivityMin, Settings.LookSensitivityMax);
	RefreshValues();
}

void UWHSettingsViewModel::InvertLookXOn()
{
	SetInvertLookX(true);
}

void UWHSettingsViewModel::InvertLookXOff()
{
	SetInvertLookX(false);
}

void UWHSettingsViewModel::InvertLookYOn()
{
	SetInvertLookY(true);
}

void UWHSettingsViewModel::InvertLookYOff()
{
	SetInvertLookY(false);
}

void UWHSettingsViewModel::SetInvertLookX(bool bInvert)
{
	Pending.bInvertLookX = bInvert;
	RefreshValues();
}

void UWHSettingsViewModel::SetInvertLookY(bool bInvert)
{
	Pending.bInvertLookY = bInvert;
	RefreshValues();
}

void UWHSettingsViewModel::SetMasterVolume(float Value)
{
	SetVolume(static_cast<int32>(EWHVolumeChannelType::Master), Value);
}

void UWHSettingsViewModel::SetMusicVolume(float Value)
{
	SetVolume(static_cast<int32>(EWHVolumeChannelType::Music), Value);
}

void UWHSettingsViewModel::SetSFXVolume(float Value)
{
	SetVolume(static_cast<int32>(EWHVolumeChannelType::SFX), Value);
}

void UWHSettingsViewModel::SetUIVolume(float Value)
{
	SetVolume(static_cast<int32>(EWHVolumeChannelType::UI), Value);
}

void UWHSettingsViewModel::SetVolume(int32 Channel, float Value)
{
	Pending.Volumes[Channel] = FMath::Clamp(FMath::RoundToFloat(Value), 0.0f, 100.0f) / 100.0f;
	PlayVolumes(Pending);
	RefreshValues();
}

void UWHSettingsViewModel::PlayVolumes(const FValues& Values) const
{
	if (UWHGameUserSettings* UserSettings = UWHGameUserSettings::Get())
	{
		for (int32 Channel = 0; Channel < static_cast<int32>(UE_ARRAY_COUNT(Values.Volumes)); ++Channel)
		{
			UserSettings->SetVolume(static_cast<EWHVolumeChannelType>(Channel), Values.Volumes[Channel]);
		}
		UserSettings->ApplyAudioVolumes(GetController());
	}
}

void UWHSettingsViewModel::PickWindowMode(int32 Index)
{
	if (Index >= 0 && Index < static_cast<int32>(UE_ARRAY_COUNT(WindowModes)))
	{
		Pending.WindowMode = WindowModes[Index];
		RefreshValues();
	}
}

void UWHSettingsViewModel::PickResolution(int32 Index)
{
	if (Pending.WindowMode != EWindowMode::WindowedFullscreen && Resolutions.IsValidIndex(Index))
	{
		Pending.Resolution = Resolutions[Index];
		RefreshValues();
	}
}

void UWHSettingsViewModel::BuildResolutionOptions()
{
	Resolutions.Reset();
	UKismetSystemLibrary::GetSupportedFullscreenResolutions(Resolutions);
	const UWHGameUserSettings* UserSettings = UWHGameUserSettings::Get();
	const FIntPoint DesktopResolution = UserSettings ? UserSettings->GetDesktopResolution() : FIntPoint::ZeroValue;
	for (const FIntPoint& Extra : { Saved.Resolution, Pending.Resolution, DesktopResolution })
	{
		if (Extra.X > 0 && Extra.Y > 0)
		{
			Resolutions.AddUnique(Extra);
		}
	}
	Resolutions.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });

	TArray<FString> Options;
	for (const FIntPoint& Resolution : Resolutions)
	{
		Options.Add(FString::Printf(TEXT("%d × %d"), Resolution.X, Resolution.Y));
	}
	UE_MVVM_SET_PROPERTY_VALUE(ResolutionOptions, Options);
}

// ---------------------------------------------------------------- 표시

void UWHSettingsViewModel::RefreshValues()
{
	UE_MVVM_SET_PROPERTY_VALUE(LookSensitivity, Pending.LookSensitivity);
	UE_MVVM_SET_PROPERTY_VALUE(LookSensitivityText, FormatDecimal(Pending.LookSensitivity, 2));
	{
		const FWHSettingsScreenSettingsStruct& ScreenSettings = GetDefault<UWHUISettings>()->SettingsScreen;
		const float Range = FMath::Max(ScreenSettings.LookSensitivityMax - ScreenSettings.LookSensitivityMin, KINDA_SMALL_NUMBER);
		UE_MVVM_SET_PROPERTY_VALUE(LookSensitivityFill, FMath::Clamp((Pending.LookSensitivity - ScreenSettings.LookSensitivityMin) / Range, 0.0f, 1.0f));
	}

	UE_MVVM_SET_PROPERTY_VALUE(InvertXOnSelectedVisibility, Shown(Pending.bInvertLookX));
	UE_MVVM_SET_PROPERTY_VALUE(InvertXOnNormalVisibility, Shown(!Pending.bInvertLookX));
	UE_MVVM_SET_PROPERTY_VALUE(InvertXOffSelectedVisibility, Shown(!Pending.bInvertLookX));
	UE_MVVM_SET_PROPERTY_VALUE(InvertXOffNormalVisibility, Shown(Pending.bInvertLookX));
	UE_MVVM_SET_PROPERTY_VALUE(InvertYOnSelectedVisibility, Shown(Pending.bInvertLookY));
	UE_MVVM_SET_PROPERTY_VALUE(InvertYOnNormalVisibility, Shown(!Pending.bInvertLookY));
	UE_MVVM_SET_PROPERTY_VALUE(InvertYOffSelectedVisibility, Shown(!Pending.bInvertLookY));
	UE_MVVM_SET_PROPERTY_VALUE(InvertYOffNormalVisibility, Shown(Pending.bInvertLookY));

	const float Percent[] = { Pending.Volumes[0] * 100.0f, Pending.Volumes[1] * 100.0f, Pending.Volumes[2] * 100.0f, Pending.Volumes[3] * 100.0f };
	UE_MVVM_SET_PROPERTY_VALUE(MasterVolume, Percent[0]);
	UE_MVVM_SET_PROPERTY_VALUE(MasterVolumeText, FText::AsNumber(FMath::RoundToInt(Percent[0])));
	UE_MVVM_SET_PROPERTY_VALUE(MasterVolumeFill, Pending.Volumes[0]);
	UE_MVVM_SET_PROPERTY_VALUE(MusicVolume, Percent[1]);
	UE_MVVM_SET_PROPERTY_VALUE(MusicVolumeText, FText::AsNumber(FMath::RoundToInt(Percent[1])));
	UE_MVVM_SET_PROPERTY_VALUE(MusicVolumeFill, Pending.Volumes[1]);
	UE_MVVM_SET_PROPERTY_VALUE(SFXVolume, Percent[2]);
	UE_MVVM_SET_PROPERTY_VALUE(SFXVolumeText, FText::AsNumber(FMath::RoundToInt(Percent[2])));
	UE_MVVM_SET_PROPERTY_VALUE(SFXVolumeFill, Pending.Volumes[2]);
	UE_MVVM_SET_PROPERTY_VALUE(UIVolume, Percent[3]);
	UE_MVVM_SET_PROPERTY_VALUE(UIVolumeText, FText::AsNumber(FMath::RoundToInt(Percent[3])));
	UE_MVVM_SET_PROPERTY_VALUE(UIVolumeFill, Pending.Volumes[3]);

	int32 ModeIndex = 0;
	for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(WindowModes)); ++Index)
	{
		if (WindowModes[Index] == Pending.WindowMode)
		{
			ModeIndex = Index;
		}
	}
	UE_MVVM_SET_PROPERTY_VALUE(WindowModeIndex, ModeIndex);
	const bool bBorderless = Pending.WindowMode == EWindowMode::WindowedFullscreen;
	const UWHGameUserSettings* UserSettings = UWHGameUserSettings::Get();
	const FIntPoint ShownResolution = bBorderless && UserSettings ? UserSettings->GetDesktopResolution() : Pending.Resolution;
	UE_MVVM_SET_PROPERTY_VALUE(ResolutionIndex, Resolutions.IndexOfByKey(ShownResolution));
	UE_MVVM_SET_PROPERTY_VALUE(bCanPickResolution, !bBorderless);
	UE_MVVM_SET_PROPERTY_VALUE(ResolutionOpacity, bBorderless ? GetDefault<UWHUISettings>()->DisabledOpacity : 1.0f);

	RefreshDirty();
}

void UWHSettingsViewModel::RefreshDirty()
{
	const bool bDirty = IsDirty();
	UE_MVVM_SET_PROPERTY_VALUE(bCanApply, bDirty);
	UE_MVVM_SET_PROPERTY_VALUE(ApplyOpacity, bDirty ? 1.0f : GetDefault<UWHUISettings>()->DisabledOpacity);
}

bool UWHSettingsViewModel::IsVideoChanged() const
{
	return Pending.WindowMode != Saved.WindowMode || Pending.Resolution != Saved.Resolution;
}

bool UWHSettingsViewModel::IsDirty() const
{
	if (!FMath::IsNearlyEqual(Pending.LookSensitivity, Saved.LookSensitivity)
		|| Pending.bInvertLookX != Saved.bInvertLookX || Pending.bInvertLookY != Saved.bInvertLookY
		|| IsVideoChanged())
	{
		return true;
	}
	for (int32 Channel = 0; Channel < static_cast<int32>(UE_ARRAY_COUNT(Pending.Volumes)); ++Channel)
	{
		if (!FMath::IsNearlyEqual(Pending.Volumes[Channel], Saved.Volumes[Channel]))
		{
			return true;
		}
	}
	for (const TPair<FName, FKey>& SavedKey : SavedKeys)
	{
		if (GetCurrentKey(SavedKey.Key) != SavedKey.Value)
		{
			return true;
		}
	}
	return false;
}

#undef LOCTEXT_NAMESPACE
