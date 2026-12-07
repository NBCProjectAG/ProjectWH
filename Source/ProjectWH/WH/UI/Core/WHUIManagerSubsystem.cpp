#include "WHUIManagerSubsystem.h"
#include "WHUISettings.h"
#include "Blueprint/UserWidget.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "GameFramework/PlayerController.h"
#include "MVVMGameSubsystem.h"
#include "Types/MVVMViewModelCollection.h"
#include "WH/Core/Loading/WHLoadingSubsystem.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/UI/InGame/WHCombatTextWidget.h"
#include "WH/UI/InGame/WHEnemyBarsWidget.h"
#include "WH/UI/InGame/WHFloorLoadingWidget.h"
#include "WH/UI/InGame/WHInteractionPromptWidget.h"
#include "WH/UI/ViewModels/WHAugmentSelectViewModel.h"
#include "WH/UI/ViewModels/WHBossViewModel.h"
#include "WH/UI/ViewModels/WHCharacterStatusViewModel.h"
#include "WH/UI/ViewModels/WHInteractionViewModel.h"
#include "WH/UI/ViewModels/WHLobbyViewModel.h"
#include "WH/UI/ViewModels/WHPartyBoardViewModel.h"
#include "WH/UI/ViewModels/WHPartyViewModel.h"
#include "WH/UI/ViewModels/WHRunInfoViewModel.h"
#include "WH/UI/ViewModels/WHRunResultViewModel.h"
#include "WH/UI/ViewModels/WHSkillBarViewModel.h"
#include "WH/UI/ViewModels/WHToastViewModel.h"
#include "WH/UI/ViewModels/WHCharacterSelectViewModel.h"
#include "WH/UI/ViewModels/WHMainMenuViewModel.h"
#include "WH/UI/ViewModels/WHSettingsViewModel.h"
#include "WH/UI/ViewModels/WHRecordArchiveViewModel.h"
#include "WH/UI/Widgets/WHConfirmPromptWidget.h"
#include "WH/UI/Widgets/WHPauseMenuWidget.h"
#include "WH/UI/Widgets/WHRunStartPromptWidget.h"
#include "WH/Core/WHPlayerController.h"
#include "WH/Core/Flow/WHFrontendFlowSubsystem.h"
#include "WH/Audio/WHMusicSubsystem.h"

namespace
{
	int32 GetLayerZOrder(EWHUILayerType Layer)
	{
		switch (Layer)
		{
		case EWHUILayerType::Menu:	return 10;
		case EWHUILayerType::Modal:	return 100;
		default:					return 0;
		}
	}

	/**
	 * ESC를 게임·위젯보다 먼저 받아 매니저에 넘긴다 (닫을 화면이 없으면 그대로 흘려보냄).
	 * 설정 화면이 키 입력을 기다리는 중이면 키·마우스 버튼을 먼저 그쪽에 넘긴다.
	 */
	class FWHUIBackInputProcessor final : public IInputProcessor
	{
	public:
		explicit FWHUIBackInputProcessor(UWHUIManagerSubsystem* InManager) : Manager(InManager) {}

		virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

		virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
		{
			UWHUIManagerSubsystem* ManagerPtr = Manager.Get();
			if (!ManagerPtr || InKeyEvent.IsRepeat())
			{
				return false;
			}
			if (ManagerPtr->HandleCapturedKey(InKeyEvent.GetKey()))
			{
				return true;
			}
			return InKeyEvent.GetKey() == EKeys::Escape && ManagerPtr->HandleBackKey();
		}

		virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
		{
			UWHUIManagerSubsystem* ManagerPtr = Manager.Get();
			return ManagerPtr && ManagerPtr->HandleCapturedKey(MouseEvent.GetEffectingButton());
		}

		virtual const TCHAR* GetDebugName() const override { return TEXT("WHUIBack"); }

	private:
		TWeakObjectPtr<UWHUIManagerSubsystem> Manager;
	};
}

void UWHUIManagerSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// 이동 직전 화면 정리. 트래블 때 엔진이 위젯을 지우긴 하지만, 매니저가 들고 있는 목록과 입력 모드도 같이 비워야 한다.
	if (UGameplayMessageSubsystem* MessageSubsystem = GetLocalPlayer()->GetGameInstance()->GetSubsystem<UGameplayMessageSubsystem>())
	{
		LoadingStartedListener = MessageSubsystem->RegisterListener(
			WHMessageTags::Loading_Started, this, &ThisClass::HandleLoadingStarted);
		FrontendPhaseListener = MessageSubsystem->RegisterListener(
			WHMessageTags::Frontend_PhaseChanged, this, &ThisClass::HandleFrontendPhaseChanged);
	}

	CreateViewModels();

	// 층 로딩화면은 첫 층 이동 때 뜨는 순간 동기 로드로 끊기지 않게 미리 올려 둔다 (레벨 이동과 무관하게 이 서브시스템이 쥐고 있음)
	const FSoftObjectPath FloorLoadingPath = GetDefault<UWHUISettings>()->FloorLoadingWidgetClass.ToSoftObjectPath();
	if (FloorLoadingPath.IsValid())
	{
		UAssetManager::GetStreamableManager().RequestAsyncLoad(FloorLoadingPath, FStreamableDelegate::CreateWeakLambda(this, [this]()
		{
			FloorLoadingWidgetClass = GetDefault<UWHUISettings>()->FloorLoadingWidgetClass.Get();
			UE_LOG(LogTemp, Log, TEXT("[WHUIManager] Floor loading widget preloaded: %s"), *GetNameSafe(FloorLoadingWidgetClass));
		}));
	}

	if (FSlateApplication::IsInitialized())
	{
		BackInputProcessor = MakeShared<FWHUIBackInputProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(BackInputProcessor);
	}
}

void UWHUIManagerSubsystem::Deinitialize()
{
	if (BackInputProcessor && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(BackInputProcessor);
	}
	BackInputProcessor.Reset();

	LoadingStartedListener.Unregister();
	FrontendPhaseListener.Unregister();
	UnbindViewModels();

	if (UMVVMGameSubsystem* MVVMSubsystem = GetLocalPlayer()->GetGameInstance()->GetSubsystem<UMVVMGameSubsystem>())
	{
		for (UWHViewModelBase* ViewModel : ViewModels)
		{
			MVVMSubsystem->GetViewModelCollection()->RemoveAllViewModelInstance(ViewModel);
		}
	}
	Super::Deinitialize();
}

void UWHUIManagerSubsystem::ShowBaseScreenAfterLoading(EWHUIBaseScreenType InBaseScreen)
{
	BaseScreen = InBaseScreen;

	UWHLoadingSubsystem* LoadingSubsystem = GetLocalPlayer()->GetGameInstance()->GetSubsystem<UWHLoadingSubsystem>();
	if (!LoadingSubsystem)
	{
		HandleLoadingScreenHidden();
		return;
	}

	FWHOnLoadingScreenHiddenDelegate Callback;
	Callback.BindDynamic(this, &ThisClass::HandleLoadingScreenHidden);
	LoadingSubsystem->RunAfterLoadingScreenHidden(Callback);
}

void UWHUIManagerSubsystem::HandleLoadingScreenHidden()
{
	APlayerController* PC = GetPlayerController();
	if (!PC)
	{
		return;
	}

	BindViewModels(PC);

	switch (BaseScreen)
	{
	case EWHUIBaseScreenType::Lobby:
		ShowLobbyScreen(PC);
		break;
	case EWHUIBaseScreenType::Frontend:
		ShowFrontendScreen();
		break;
	default:
		ShowInGameScreen(PC);
		break;
	}
}

void UWHUIManagerSubsystem::ShowLobbyScreen(APlayerController* PC)
{
	// 같은 컨트롤러로 이미 떠 있으면 그대로 둔다
	if (LobbyWidget && LobbyWidget->GetOwningPlayer() == PC && LobbyWidget->IsInViewport())
	{
		return;
	}
	LobbyWidget = PushWidget(EWHUILayerType::Modal, GetDefault<UWHUISettings>()->LobbyRoomWidgetClass.LoadSynchronous());
}

void UWHUIManagerSubsystem::ShowFrontendScreen()
{
	const UWHFrontendFlowSubsystem* Flow = GetLocalPlayer()->GetGameInstance()->GetSubsystem<UWHFrontendFlowSubsystem>();
	const EWHFrontendPhaseType Phase = Flow ? Flow->GetCurrentPhase() : EWHFrontendPhaseType::None;
	APlayerController* PC = GetPlayerController();

	if (Phase != EWHFrontendPhaseType::CharacterSelect)
	{
		CharacterSelectViewModel->Hide();
	}

	if (Phase == EWHFrontendPhaseType::MainMenu)
	{
		// 같은 컨트롤러로 이미 떠 있으면 그대로 둔다
		if (MainMenuWidget && MainMenuWidget->GetOwningPlayer() == PC && MainMenuWidget->IsInViewport())
		{
			return;
		}
		MainMenuWidget = PushWidget(EWHUILayerType::Modal, GetDefault<UWHUISettings>()->MainMenuWidgetClass.LoadSynchronous());
		if (!MainMenuWidget)
		{
			UE_LOG(LogTemp, Warning, TEXT("[WHUIManager] MainMenuWidgetClass is not set in Project Settings > WH UI"));
		}
		return;
	}

	if (MainMenuWidget)
	{
		PopWidget(MainMenuWidget);
	}
	if (Phase == EWHFrontendPhaseType::CharacterSelect)
	{
		CharacterSelectViewModel->Open();
		return;
	}
	// 나머지 단계(튜토리얼 영상 등)의 화면은 아직 없다
	UE_LOG(LogTemp, Log, TEXT("[WHUIManager] Frontend phase %s has no screen yet"), *UEnum::GetValueAsString(Phase));
}

void UWHUIManagerSubsystem::HandleFrontendPhaseChanged(FGameplayTag Channel, const FWHFrontendPhaseChangedStruct& Message)
{
	UE_LOG(LogTemp, Log, TEXT("[WHUIManager] Frontend.PhaseChanged %s -> %s"),
		*UEnum::GetValueAsString(Message.PreviousPhase), *UEnum::GetValueAsString(Message.NewPhase));
	// 프론트엔드 기본 화면이 떠 있는 레벨(L_MainMenu)에서만 화면을 갈아 끼운다. 레벨 이동이 따르는 단계는 로딩이 화면을 치운다
	if (BaseScreen == EWHUIBaseScreenType::Frontend && bViewModelsBound)
	{
		ShowFrontendScreen();
	}
}

void UWHUIManagerSubsystem::ShowConfirmPrompt(FWHConfirmPromptArgs&& Args)
{
	if (UWHConfirmPromptWidget* Prompt = Cast<UWHConfirmPromptWidget>(PushWidget(EWHUILayerType::Modal, UWHConfirmPromptWidget::StaticClass())))
	{
		Prompt->Setup(MoveTemp(Args));
	}
}

bool UWHUIManagerSubsystem::HandleCapturedKey(const FKey& Key)
{
	if (!SettingsViewModel || !SettingsViewModel->IsWaitingForKey())
	{
		return false;
	}
	// 설정 화면이 맨 위일 때만 (확인창이 덮고 있으면 그쪽 입력)
	if (WidgetStack.IsEmpty() || WidgetStack.Last().ScreenViewModel.Get() != SettingsViewModel.Get())
	{
		return false;
	}
	return SettingsViewModel->HandleCapturedKey(Key);
}

void UWHUIManagerSubsystem::ShowInGameScreen(APlayerController* PC)
{
	// 같은 컨트롤러로 이미 떠 있으면 그대로 둔다. 레벨이 바뀌어 컨트롤러가 달라졌으면 새로 만든다.
	if (HUDWidget && HUDWidget->GetOwningPlayer() == PC && HUDWidget->IsInViewport())
	{
		return;
	}

	TSubclassOf<UUserWidget> HUDClass = GetDefault<UWHUISettings>()->HUDWidgetClass.LoadSynchronous();
	if (!HUDClass)
	{
		return;
	}

	HUDWidget = CreateWidget<UUserWidget>(PC, HUDClass);
	if (HUDWidget)
	{
		HUDWidget->AddToPlayerScreen(GetLayerZOrder(EWHUILayerType::Game));
	}

	// 월드 위치에 붙는 표시(적 체력바, 전투 숫자, 상호작용 안내)는 HUD 아래에 깐다
	for (UUserWidget* Widget : WorldWidgets)
	{
		if (Widget)
		{
			Widget->RemoveFromParent();
		}
	}
	WorldWidgets.Reset();
	for (const TSubclassOf<UUserWidget>& WidgetClass : { TSubclassOf<UUserWidget>(UWHEnemyBarsWidget::StaticClass()),
		TSubclassOf<UUserWidget>(UWHCombatTextWidget::StaticClass()), TSubclassOf<UUserWidget>(UWHInteractionPromptWidget::StaticClass()) })
	{
		if (UUserWidget* Widget = CreateWidget<UUserWidget>(PC, WidgetClass))
		{
			Widget->AddToPlayerScreen(GetLayerZOrder(EWHUILayerType::Game) - 1);
			WorldWidgets.Add(Widget);
		}
	}

	// 튜토리얼 목표 안내: 진행을 받기 전엔 스스로 숨어 있다 (튜토리얼 레벨에서만 보임)
	if (TSubclassOf<UUserWidget> TutorialClass = GetDefault<UWHUISettings>()->Tutorial.ObjectiveWidgetClass.LoadSynchronous())
	{
		if (UUserWidget* Widget = CreateWidget<UUserWidget>(PC, TutorialClass))
		{
			Widget->AddToPlayerScreen(GetLayerZOrder(EWHUILayerType::Game) - 1);
			WorldWidgets.Add(Widget);
		}
	}
}

UUserWidget* UWHUIManagerSubsystem::PushWidget(EWHUILayerType Layer, TSubclassOf<UUserWidget> WidgetClass, bool bBlockGameInput)
{
	APlayerController* PC = GetPlayerController();
	if (!PC || !WidgetClass)
	{
		return nullptr;
	}

	UUserWidget* Widget = CreateWidget<UUserWidget>(PC, WidgetClass);
	if (!Widget)
	{
		return nullptr;
	}

	// 덮이는 창의 포커스를 기억해 둔다 (새 창이 만들어지며 포커스를 가져가기 전에)
	if (Layer != EWHUILayerType::Game && !WidgetStack.IsEmpty())
	{
		if (const TSharedPtr<FSlateUser> SlateUser = GetLocalPlayer()->GetSlateUser())
		{
			WidgetStack.Last().LastFocusedWidget = SlateUser->GetFocusedWidget();
		}
	}

	Widget->AddToPlayerScreen(GetLayerZOrder(Layer));

	// Game 레이어는 입력 모드를 바꾸지 않으니 쌓지 않는다
	if (Layer != EWHUILayerType::Game)
	{
		WidgetStack.Add({ Widget, Layer, bBlockGameInput });
		ApplyInputMode();
	}
	return Widget;
}

void UWHUIManagerSubsystem::PopWidget(UUserWidget* Widget)
{
	if (!Widget)
	{
		return;
	}

	Widget->RemoveFromParent();
	if (Widget == HUDWidget)
	{
		HUDWidget = nullptr;
		return;
	}
	if (Widget == LobbyWidget)
	{
		LobbyWidget = nullptr;
	}
	if (Widget == MainMenuWidget)
	{
		MainMenuWidget = nullptr;
	}

	if (WidgetStack.RemoveAll([Widget](const FWHUIStackEntryStruct& Entry) { return Entry.Widget == Widget; }) > 0)
	{
		ApplyInputMode();
	}
}

void UWHUIManagerSubsystem::BringToFront(UUserWidget* Widget)
{
	const int32 Index = WidgetStack.IndexOfByPredicate([Widget](const FWHUIStackEntryStruct& Entry) { return Entry.Widget == Widget; });
	if (Index == INDEX_NONE || Index == WidgetStack.Num() - 1)
	{
		return;
	}
	// 위에 다른 레이어(확인창 등)가 있으면 그 위로 올리지 않는다
	const FWHUIStackEntryStruct Entry = WidgetStack[Index];
	for (int32 Above = Index + 1; Above < WidgetStack.Num(); ++Above)
	{
		if (WidgetStack[Above].Layer != Entry.Layer)
		{
			return;
		}
	}
	WidgetStack.RemoveAt(Index);
	WidgetStack.Add(Entry);

	// 화면에 붙은 틀(뷰포트 캔버스)만 떼었다 같은 Z로 다시 붙이면 같은 Z 중 맨 뒤(맨 위)에 그려진다. 위젯은 그대로라 상태가 남는다
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	const TSharedPtr<SWidget> SlateWidget = Widget->GetCachedWidget();
	const TSharedPtr<SWidget> Host = SlateWidget ? SlateWidget->GetParentWidget() : nullptr;
	if (UGameViewportClient* ViewportClient = LocalPlayer ? LocalPlayer->ViewportClient : nullptr; ViewportClient && Host)
	{
		ViewportClient->RemoveViewportWidgetForPlayer(LocalPlayer, Host.ToSharedRef());
		ViewportClient->AddViewportWidgetForPlayer(LocalPlayer, Host.ToSharedRef(), GetLayerZOrder(Entry.Layer));
	}
	ApplyInputMode();
}

void UWHUIManagerSubsystem::ShowFloorLoading(int32 Floor, const FText& RegionName, const FText& Lore)
{
	CurrentRegionName = RegionName;

	// 맵 이동 직후의 층(1층, 이어 하기)은 레벨 로딩화면이 층 준비까지 덮는다 (AWHGameMode::ReleaseLoadingScreens)
	const UWHLoadingSubsystem* LoadingSubsystem = GetLocalPlayer()->GetGameInstance()->GetSubsystem<UWHLoadingSubsystem>();
	if (LoadingSubsystem && LoadingSubsystem->IsLoadingScreenActive())
	{
		UE_LOG(LogTemp, Log, TEXT("[WHUIManager] ShowFloorLoading(%d) skipped: level loading screen is covering this floor"), Floor);
		return;
	}

	const UWHUISettings* Settings = GetDefault<UWHUISettings>();
	if (!FloorLoadingWidgetClass)
	{
		// 프리로드가 아직 안 끝났으면 지금 올린다 (여기서 끊김이 생긴다)
		FloorLoadingWidgetClass = Settings->FloorLoadingWidgetClass.LoadSynchronous();
		if (FloorLoadingWidgetClass)
		{
			UE_LOG(LogTemp, Warning, TEXT("[WHUIManager] ShowFloorLoading(%d): widget was not preloaded yet, loaded synchronously"), Floor);
		}
	}
	const TSubclassOf<UWHFloorLoadingWidget> WidgetClass = FloorLoadingWidgetClass;
	if (!WidgetClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHUIManager] ShowFloorLoading(%d) skipped: FloorLoadingWidgetClass is not set in Project Settings > WH UI"), Floor);
		return;
	}

	if (FloorLoadingWidget)
	{
		PopWidget(FloorLoadingWidget);
		FloorLoadingWidget = nullptr;
	}

	FloorLoadingWidget = Cast<UWHFloorLoadingWidget>(PushWidget(EWHUILayerType::Modal, WidgetClass));
	if (!FloorLoadingWidget)
	{
		return;
	}

	// 입력은 막되(Modal 입력 모드) 로딩화면에 마우스 커서는 보이지 않게
	if (APlayerController* PC = GetPlayerController())
	{
		PC->SetShowMouseCursor(false);
	}

	UE_LOG(LogTemp, Log, TEXT("[WHUIManager] ShowFloorLoading(%d): region '%s'"), Floor, *RegionName.ToString());
	FloorLoadingWidget->OnOutroFinished.AddDynamic(this, &ThisClass::HandleFloorLoadingOutroFinished);
	FloorLoadingWidget->PlayIntro(Floor, RegionName, Lore);
	SetMusicFloorLoadingShown(true);
}

void UWHUIManagerSubsystem::SetMusicFloorLoadingShown(bool bShown) const
{
	// 층 로딩화면 동안 BGM을 줄인다 (데디 서버에는 음악 서브시스템이 없다)
	if (UWHMusicSubsystem* Music = GetLocalPlayer()->GetGameInstance()->GetSubsystem<UWHMusicSubsystem>())
	{
		Music->SetFloorLoadingShown(bShown);
	}
}

void UWHUIManagerSubsystem::ShowRunStartPrompt()
{
	if (RunStartPrompt.IsValid() && RunStartPrompt->IsInViewport())
	{
		return;
	}
	RunStartPrompt = PushWidget(EWHUILayerType::Modal, UWHRunStartPromptWidget::StaticClass());
}

void UWHUIManagerSubsystem::HideFloorLoading()
{
	if (!FloorLoadingWidget)
	{
		UE_LOG(LogTemp, Log, TEXT("[WHUIManager] HideFloorLoading ignored: no floor loading screen is showing (skipped under the level loading screen?)"));
		return;
	}
	FloorLoadingWidget->RequestOutro();
	SetMusicFloorLoadingShown(false);
}

void UWHUIManagerSubsystem::HandleFloorLoadingOutroFinished()
{
	PopWidget(FloorLoadingWidget);
	FloorLoadingWidget = nullptr;
}

void UWHUIManagerSubsystem::ClearAll()
{
	for (const FWHUIStackEntryStruct& Entry : WidgetStack)
	{
		if (Entry.Widget)
		{
			Entry.Widget->RemoveFromParent();
		}
	}
	WidgetStack.Reset();
	AugmentSelectWidget = nullptr;
	if (FloorLoadingWidget)
	{
		SetMusicFloorLoadingShown(false);
	}
	FloorLoadingWidget = nullptr;
	LobbyWidget = nullptr;
	MainMenuWidget = nullptr;
	for (FWHUIScreenStruct& Screen : Screens)
	{
		Screen.Widget = nullptr;
	}

	if (HUDWidget)
	{
		HUDWidget->RemoveFromParent();
		HUDWidget = nullptr;
	}

	for (UUserWidget* Widget : WorldWidgets)
	{
		if (Widget)
		{
			Widget->RemoveFromParent();
		}
	}
	WorldWidgets.Reset();

	ApplyInputMode();
}

void UWHUIManagerSubsystem::HandleLoadingStarted(FGameplayTag Channel, const FWHLoadingMessageStruct& Message)
{
	ClearAll();
	UnbindViewModels();
}

void UWHUIManagerSubsystem::HandleAugmentSelectVisibilityChanged(bool bVisible)
{
	if (bVisible && !AugmentSelectWidget)
	{
		AugmentSelectWidget = PushWidget(EWHUILayerType::Menu, GetDefault<UWHUISettings>()->AugmentSelectWidgetClass.LoadSynchronous());
	}
	else if (!bVisible && AugmentSelectWidget)
	{
		PopWidget(AugmentSelectWidget);
		AugmentSelectWidget = nullptr;
	}
}

void UWHUIManagerSubsystem::HandleScreenVisibilityChanged(bool bVisible, UWHScreenViewModelBase* ViewModel)
{
	FWHUIScreenStruct* Screen = Screens.FindByPredicate([ViewModel](const FWHUIScreenStruct& Entry) { return Entry.ViewModel == ViewModel; });
	if (!Screen)
	{
		return;
	}

	if (bVisible && !Screen->Widget)
	{
		// 런이 끝났으니 열려 있던 지도·설정·증강 선택 등은 닫고 결과만 띄운다 (결과를 닫았을 때 끝난 런의 창이 되살아나지 않게)
		if (ViewModel->IsA<UWHRunResultViewModel>())
		{
			CloseAllWindows();
		}
		Screen->Widget = PushWidget(Screen->Layer, Screen->WidgetClass.LoadSynchronous());
		if (Screen->Widget && WidgetStack.Num() > 0 && WidgetStack.Last().Widget == Screen->Widget)
		{
			WidgetStack.Last().ScreenViewModel = ViewModel;
		}
	}
	else if (!bVisible && Screen->Widget)
	{
		UUserWidget* Widget = Screen->Widget;
		Screen->Widget = nullptr;
		PopWidget(Widget);
	}
}

void UWHUIManagerSubsystem::CloseAllWindows()
{
	// 뷰모델이 여닫는 창은 뷰모델로 닫아야 다음에 다시 열린다 (닫히면서 스택에서 빠진다)
	for (int32 Index = WidgetStack.Num() - 1; Index >= 0; --Index)
	{
		if (!WidgetStack.IsValidIndex(Index))
		{
			continue;
		}
		const FWHUIStackEntryStruct Entry = WidgetStack[Index];
		if (Entry.ScreenViewModel)
		{
			Entry.ScreenViewModel->ForceClose();
		}
		else if (Entry.Widget && Entry.Widget == AugmentSelectWidget)
		{
			AugmentSelectViewModel->Close();
		}
		else
		{
			PopWidget(Entry.Widget);
		}
	}
}

bool UWHUIManagerSubsystem::HandleBackKey()
{
	if (WidgetStack.IsEmpty())
	{
		return TryOpenPauseMenu();
	}

	// 이 플레이어 화면의 맨 위 위젯이 포커스를 가질 때만 (PIE 창이 여럿이면 다른 창의 ESC는 무시)
	const FWHUIStackEntryStruct& Top = WidgetStack.Last();
	if (Top.Widget && Top.Widget == PauseMenuWidget.Get())
	{
		if (!(Top.Widget->HasKeyboardFocus() || Top.Widget->HasFocusedDescendants()))
		{
			return false;
		}
		PauseMenuWidget->Resume();
		return true;
	}
	UWHScreenViewModelBase* ViewModel = Top.ScreenViewModel;
	if (!ViewModel || !ViewModel->CanCloseWithBack() || !Top.Widget
		|| !(Top.Widget->HasKeyboardFocus() || Top.Widget->HasFocusedDescendants()))
	{
		return false;
	}

	ViewModel->Close();
	return true;
}

UWHSettingsViewModel* UWHUIManagerSubsystem::GetSettingsViewModel() const
{
	return SettingsViewModel;
}

UWHRecordArchiveViewModel* UWHUIManagerSubsystem::GetRecordArchiveViewModel() const
{
	return RecordArchiveViewModel;
}

bool UWHUIManagerSubsystem::TryOpenPauseMenu()
{
	// 게임 화면(HUD)이 떠 있고 로딩·층 로딩이 아닐 때만
	APlayerController* PC = GetPlayerController();
	if (!PC || BaseScreen != EWHUIBaseScreenType::InGame || !HUDWidget || !HUDWidget->IsInViewport() || FloorLoadingWidget)
	{
		return false;
	}
	const UWHLoadingSubsystem* LoadingSubsystem = GetLocalPlayer()->GetGameInstance()->GetSubsystem<UWHLoadingSubsystem>();
	if (LoadingSubsystem && LoadingSubsystem->IsLoadingScreenActive())
	{
		return false;
	}
	// 컷신은 ESC가 건너뛰기 (컷신 입력)
	const AWHPlayerController* WHPC = Cast<AWHPlayerController>(PC);
	if (WHPC && WHPC->IsPlayingCutscene())
	{
		return false;
	}
	UWHPauseMenuWidget* Menu = Cast<UWHPauseMenuWidget>(PushWidget(EWHUILayerType::Modal, UWHPauseMenuWidget::StaticClass(), true));
	if (!Menu)
	{
		return false;
	}
	Menu->Setup(CurrentRegionName);
	PauseMenuWidget = Menu;
	return true;
}

void UWHUIManagerSubsystem::CreateViewModels()
{
	UMVVMGameSubsystem* MVVMSubsystem = GetLocalPlayer()->GetGameInstance()->GetSubsystem<UMVVMGameSubsystem>();

	auto Add = [this, MVVMSubsystem](TSubclassOf<UWHViewModelBase> Class, FName Name)
	{
		UWHViewModelBase* ViewModel = NewObject<UWHViewModelBase>(this, Class);
		ViewModels.Add(ViewModel);
		if (MVVMSubsystem)
		{
			MVVMSubsystem->GetViewModelCollection()->AddViewModelInstance(FMVVMViewModelContext{ Class, Name }, ViewModel);
		}
		return ViewModel;
	};

	Add(UWHCharacterStatusViewModel::StaticClass(), TEXT("PlayerStatus"));
	Add(UWHSkillBarViewModel::StaticClass(), TEXT("SkillBar"));
	Add(UWHPartyViewModel::StaticClass(), TEXT("Party"));
	Add(UWHRunInfoViewModel::StaticClass(), TEXT("RunInfo"));
	Add(UWHBossViewModel::StaticClass(), TEXT("Boss"));
	Add(UWHInteractionViewModel::StaticClass(), TEXT("Interaction"));
	Add(UWHToastViewModel::StaticClass(), TEXT("Toast"));
	AugmentSelectViewModel = Cast<UWHAugmentSelectViewModel>(Add(UWHAugmentSelectViewModel::StaticClass(), TEXT("AugmentSelect")));
	AugmentSelectViewModel->OnVisibilityChanged.AddUObject(this, &ThisClass::HandleAugmentSelectVisibilityChanged);
	Add(UWHLobbyViewModel::StaticClass(), TEXT("Lobby"));

	const UWHUISettings* Settings = GetDefault<UWHUISettings>();
	AddScreen(Cast<UWHScreenViewModelBase>(Add(UWHRunResultViewModel::StaticClass(), TEXT("RunResult"))), Settings->RunResultWidgetClass, EWHUILayerType::Modal);
	AddScreen(Cast<UWHScreenViewModelBase>(Add(UWHPartyBoardViewModel::StaticClass(), TEXT("PartyBoard"))), Settings->PartyBoardWidgetClass, EWHUILayerType::Modal);
	SettingsViewModel = Cast<UWHSettingsViewModel>(Add(UWHSettingsViewModel::StaticClass(), TEXT("Settings")));
	AddScreen(SettingsViewModel, Settings->SettingsWidgetClass, EWHUILayerType::Modal);
	RecordArchiveViewModel = Cast<UWHRecordArchiveViewModel>(Add(UWHRecordArchiveViewModel::StaticClass(), TEXT("RecordArchive")));
	AddScreen(RecordArchiveViewModel, Settings->RecordArchiveWidgetClass, EWHUILayerType::Modal);
	UWHMainMenuViewModel* MainMenu = Cast<UWHMainMenuViewModel>(Add(UWHMainMenuViewModel::StaticClass(), TEXT("MainMenu")));
	MainMenu->SetSettingsViewModel(SettingsViewModel);
	MainMenu->SetRecordArchiveViewModel(RecordArchiveViewModel);
	CharacterSelectViewModel = Cast<UWHCharacterSelectViewModel>(Add(UWHCharacterSelectViewModel::StaticClass(), TEXT("CharacterSelect")));
	AddScreen(CharacterSelectViewModel, Settings->CharacterSelectWidgetClass, EWHUILayerType::Modal);
}

void UWHUIManagerSubsystem::AddScreen(UWHScreenViewModelBase* ViewModel, const TSoftClassPtr<UUserWidget>& WidgetClass, EWHUILayerType Layer)
{
	FWHUIScreenStruct& Screen = Screens.AddDefaulted_GetRef();
	Screen.ViewModel = ViewModel;
	Screen.WidgetClass = WidgetClass;
	Screen.Layer = Layer;
	ViewModel->OnVisibilityChanged.AddUObject(this, &ThisClass::HandleScreenVisibilityChanged, ViewModel);
}

void UWHUIManagerSubsystem::BindViewModels(APlayerController* PC)
{
	if (bViewModelsBound && BoundController.Get() == PC)
	{
		return;
	}
	UnbindViewModels();

	BoundController = PC;
	bViewModelsBound = true;
	for (UWHViewModelBase* ViewModel : ViewModels)
	{
		ViewModel->Bind(PC);
	}
}

void UWHUIManagerSubsystem::UnbindViewModels()
{
	if (!bViewModelsBound)
	{
		return;
	}
	// 트래블로 컨트롤러가 이미 사라졌어도 GMR 구독(게임 인스턴스 소속)은 풀어야 한다
	for (UWHViewModelBase* ViewModel : ViewModels)
	{
		ViewModel->Unbind();
	}
	BoundController.Reset();
	bViewModelsBound = false;
}

void UWHUIManagerSubsystem::ApplyInputMode()
{
	// 메뉴/모달이 떠 있는 동안은 뒤에 남은 상호작용 안내("[F] 화톳불")를 숨긴다
	for (UWHViewModelBase* ViewModel : ViewModels)
	{
		if (UWHInteractionViewModel* Interaction = Cast<UWHInteractionViewModel>(ViewModel))
		{
			Interaction->SetSuppressed(!WidgetStack.IsEmpty());
		}
	}

	for (UUserWidget* Widget : WorldWidgets)
	{
		if (Cast<UWHInteractionPromptWidget>(Widget))
		{
			Widget->SetVisibility(WidgetStack.IsEmpty() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		}
	}

	APlayerController* PC = GetPlayerController();
	if (!PC)
	{
		return;
	}

	if (WidgetStack.IsEmpty())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
		return;
	}

	FWHUIStackEntryStruct& Top = WidgetStack.Last();

	// 포커스: 덮였다 돌아온 창이면 그때 포커스를 갖던 위젯, 창 안에 이미 포커스가 있으면 그대로(확인창의 확인 버튼 등), 아니면 창 자체
	TSharedPtr<SWidget> FocusTarget = Top.LastFocusedWidget.Pin();
	Top.LastFocusedWidget.Reset();
	if (!FocusTarget.IsValid())
	{
		const TSharedPtr<FSlateUser> SlateUser = GetLocalPlayer()->GetSlateUser();
		FocusTarget = SlateUser && Top.Widget->HasFocusedDescendants() ? SlateUser->GetFocusedWidget() : Top.Widget->TakeWidget();
	}

	if (Top.Layer == EWHUILayerType::Modal || Top.bBlockGameInput)
	{
		if (Top.bBlockGameInput)
		{
			PC->FlushPressedKeys(); // 누르던 이동키가 계속 먹지 않게
		}
		FInputModeUIOnly InputMode;
		InputMode.SetWidgetToFocus(FocusTarget);
		PC->SetInputMode(InputMode);
	}
	else
	{
		FInputModeGameAndUI InputMode;
		InputMode.SetWidgetToFocus(FocusTarget);
		InputMode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(InputMode);
	}
	PC->SetShowMouseCursor(true);
}

APlayerController* UWHUIManagerSubsystem::GetPlayerController() const
{
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	return LocalPlayer ? LocalPlayer->GetPlayerController(LocalPlayer->GetWorld()) : nullptr;
}
