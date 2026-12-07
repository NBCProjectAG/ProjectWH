#include "WHMainMenuViewModel.h"
#include "WHSettingsViewModel.h"
#include "WHRecordArchiveViewModel.h"
#include "GameFramework/PlayerController.h"
#include "GeneralProjectSettings.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Kismet/KismetSystemLibrary.h"
#include "WH/Core/Flow/WHFrontendFlowSubsystem.h"
#include "WH/UI/Core/WHUIManagerSubsystem.h"
#include "WH/UI/Widgets/WHConfirmPromptWidget.h"

#define LOCTEXT_NAMESPACE "WHMainMenu"

void UWHMainMenuItemViewModel::Init(const FWHMainMenuItemSettingsStruct& InSettings, float DisabledOpacity)
{
	Action = InSettings.Action;
	UE_MVVM_SET_PROPERTY_VALUE(Label, InSettings.Label);
	UE_MVVM_SET_PROPERTY_VALUE(bEnabled, InSettings.bEnabled);
	UE_MVVM_SET_PROPERTY_VALUE(Opacity, InSettings.bEnabled ? 1.0f : DisabledOpacity);
}

void UWHMainMenuItemViewModel::SetSelected(bool bInSelected)
{
	UE_MVVM_SET_PROPERTY_VALUE(bSelected, bInSelected);
	UE_MVVM_SET_PROPERTY_VALUE(SelectedVisibility, bInSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	UE_MVVM_SET_PROPERTY_VALUE(NormalVisibility, bInSelected ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

void UWHMainMenuItemViewModel::Select()
{
	if (bEnabled)
	{
		OnSelectRequested.ExecuteIfBound(this);
	}
}

void UWHMainMenuItemViewModel::Click()
{
	if (bEnabled)
	{
		OnClicked.ExecuteIfBound(this);
	}
}

void UWHMainMenuViewModel::Bind(APlayerController* InController)
{
	Super::Bind(InController);
	RebuildItems();

	const UWHUISettings* Settings = GetDefault<UWHUISettings>();
	const FString& Version = GetDefault<UGeneralProjectSettings>()->ProjectVersion;
	UE_MVVM_SET_PROPERTY_VALUE(VersionText, Settings->VersionFormat.IsEmpty()
		? FText::FromString(Version) : FText::Format(Settings->VersionFormat, FText::FromString(Version)));
}

void UWHMainMenuViewModel::RebuildItems()
{
	const UWHUISettings* Settings = GetDefault<UWHUISettings>();

	TArray<TObjectPtr<UWHMainMenuItemViewModel>> NewItems;
	UWHMainMenuItemViewModel* FirstEnabled = nullptr;
	for (const FWHMainMenuItemSettingsStruct& ItemSettings : Settings->MainMenuItems)
	{
		UWHMainMenuItemViewModel* Item = NewObject<UWHMainMenuItemViewModel>(this);
		Item->Init(ItemSettings, Settings->DisabledOpacity);
		Item->OnSelectRequested.BindUObject(this, &ThisClass::HandleSelectRequested);
		Item->OnClicked.BindUObject(this, &ThisClass::HandleItemClicked);
		NewItems.Add(Item);
		if (!FirstEnabled && Item->IsEnabled())
		{
			FirstEnabled = Item;
		}
	}
	// 처음 열리면 첫 줄("게임 시작")이 선택돼 있다
	if (FirstEnabled)
	{
		FirstEnabled->SetSelected(true);
	}
	UE_MVVM_SET_PROPERTY_VALUE(Items, NewItems);
}

void UWHMainMenuViewModel::HandleSelectRequested(UWHMainMenuItemViewModel* Item)
{
	for (UWHMainMenuItemViewModel* Other : Items)
	{
		Other->SetSelected(Other == Item);
	}
}

void UWHMainMenuViewModel::HandleItemClicked(UWHMainMenuItemViewModel* Item)
{
	HandleSelectRequested(Item);
	switch (Item->GetAction())
	{
	case EWHMainMenuActionType::StartGame:		StartGame(); break;
	case EWHMainMenuActionType::OpenSettings:	OpenSettings(); break;
	case EWHMainMenuActionType::OpenRecordArchive:	OpenRecordArchive(); break;
	case EWHMainMenuActionType::OpenCredits:	OpenCredits(); break;
	case EWHMainMenuActionType::Quit:			RequestQuit(); break;
	}
}

void UWHMainMenuViewModel::SetSettingsViewModel(UWHSettingsViewModel* InSettings)
{
	SettingsViewModel = InSettings;
}

void UWHMainMenuViewModel::StartGame()
{
	const APlayerController* PC = GetController();
	UWHFrontendFlowSubsystem* Flow = PC && PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<UWHFrontendFlowSubsystem>() : nullptr;
	if (Flow)
	{
		UE_LOG(LogTemp, Log, TEXT("[WHMainMenu] StartGame -> StartGameFlow"));
		Flow->StartGameFlow();
	}
}

void UWHMainMenuViewModel::OpenSettings()
{
	if (UWHSettingsViewModel* Settings = SettingsViewModel.Get())
	{
		Settings->Open();
	}
}

void UWHMainMenuViewModel::SetRecordArchiveViewModel(UWHRecordArchiveViewModel* InArchive)
{
	RecordArchiveViewModel = InArchive;
}

void UWHMainMenuViewModel::OpenRecordArchive()
{
	if (UWHRecordArchiveViewModel* Archive = RecordArchiveViewModel.Get())
	{
		Archive->Open();
	}
}

void UWHMainMenuViewModel::OpenCredits()
{
	UE_LOG(LogTemp, Log, TEXT("[WHMainMenu] Credits screen does not exist yet"));
}

void UWHMainMenuViewModel::RequestQuit()
{
	APlayerController* PC = GetController();
	UWHUIManagerSubsystem* UIManager = PC ? ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(PC->GetLocalPlayer()) : nullptr;
	if (!UIManager)
	{
		return;
	}

	FWHConfirmPromptArgs Args;
	Args.Message = LOCTEXT("QuitMessage", "게임을 종료할까요?");
	Args.ConfirmLabel = LOCTEXT("QuitConfirm", "종료");
	Args.CancelLabel = LOCTEXT("QuitCancel", "취소");
	Args.OnConfirm = [WeakPC = TWeakObjectPtr<APlayerController>(PC)]()
	{
		if (APlayerController* QuitPC = WeakPC.Get())
		{
			UKismetSystemLibrary::QuitGame(QuitPC, QuitPC, EQuitPreference::Quit, false);
		}
	};
	UIManager->ShowConfirmPrompt(MoveTemp(Args));
}

#undef LOCTEXT_NAMESPACE
