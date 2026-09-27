#include "TransitionScreenSubsystem.h"

#include "DefaultAssetPreloader.h"
#include "ITransitionScreenWidget.h"
#include "TransitionScreenSettings.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/GameViewportSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "UObject/UObjectGlobals.h"

namespace
{
	FText StatusTextForState(ETransitionScreenStateType State)
	{
		switch (State)
		{
		case ETransitionScreenStateType::WaitingPreload:
			return NSLOCTEXT("TransitionScreen", "WaitingPreload", "Loading...");
		case ETransitionScreenStateType::WaitingController:
			return NSLOCTEXT("TransitionScreen", "WaitingController", "Loading...");
		case ETransitionScreenStateType::WaitingWarmup:
			return NSLOCTEXT("TransitionScreen", "WaitingWarmup", "Almost there...");
		case ETransitionScreenStateType::WaitingHideDelay:
			return NSLOCTEXT("TransitionScreen", "WaitingHideDelay", "Ready!");
		default:
			return FText::GetEmpty();
		}
	}
}

void UTransitionScreenSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	StateMachine.OnStateChanged.AddUObject(this, &UTransitionScreenSubsystem::HandleStateChanged);
	StateMachine.OnTimerRequested.AddUObject(this, &UTransitionScreenSubsystem::HandleTimerRequested);
	StateMachine.OnLocalReady.AddUObject(this, &UTransitionScreenSubsystem::HandleLocalReady);

	AssetPreloader = MakeUnique<FDefaultAssetPreloader>();

	PostLoadMapDelegateHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UTransitionScreenSubsystem::HandleLevelPostLoad);
}

void UTransitionScreenSubsystem::Deinitialize()
{
	ClearAllTickers();
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapDelegateHandle);
	HideWidget();

	Super::Deinitialize();
}

UWorld* UTransitionScreenSubsystem::GetWorld() const
{
	return GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
}

void UTransitionScreenSubsystem::RequestTransition(const FTransitionRequest& Request)
{
	if (bIsHandlingStateChange)
	{
		// Called reentrantly from inside HandleStateChanged's broadcast (e.g. a project handler
		// calling RequestTransition from inside OnTransitionScreenHidden). Defer to next tick
		// instead of recursing into the middle of the current state change -- see the comment on
		// bIsHandlingStateChange.
		if (UWorld* World = GetWorld())
		{
			TWeakObjectPtr<UTransitionScreenSubsystem> WeakThis(this);
			FTransitionRequest DeferredRequest = Request;
			World->GetTimerManager().SetTimerForNextTick([WeakThis, DeferredRequest]()
			{
				if (UTransitionScreenSubsystem* StrongThis = WeakThis.Get())
				{
					StrongThis->RequestTransition(DeferredRequest);
				}
			});
		}
		return;
	}

	const ETransitionScreenStateType CurrentState = StateMachine.GetCurrentState();
	if (CurrentState != ETransitionScreenStateType::Idle && CurrentState != ETransitionScreenStateType::Hidden)
	{
		UE_LOG(LogTransitionScreen, Warning, TEXT("RequestTransition ignored: a transition is already in progress (state=%s)."),
			*UEnum::GetValueAsString(CurrentState));
		return;
	}

	ClearAllTickers();
	ActiveRequest = Request;

	ShowWidget();
	StateMachine.Begin();

	if (!AssetPreloader.IsValid())
	{
		AssetPreloader = MakeUnique<FDefaultAssetPreloader>();
	}
	AssetPreloader->PreloadAssets(Request.AssetTypesToPreload,
		FSimpleDelegate::CreateUObject(this, &UTransitionScreenSubsystem::HandleAssetsPreloaded));

	// A networked transition (GameMode-driven ServerTravel) sets this false: the client must not
	// independently call OpenLevel, but WaitingPreload's level-ready detection still works as-is,
	// since it reacts to ANY level finishing loading while in that state, not specifically to a
	// load this subsystem itself kicked off.
	if (Request.bPerformLocalOpenLevel)
	{
		UWorld* World = GetWorld();
		FName LevelToOpen = NAME_None;
		const FString LevelPackageName = Request.TargetLevel.ToSoftObjectPath().GetLongPackageName();
		if (!LevelPackageName.IsEmpty())
		{
			LevelToOpen = FName(*LevelPackageName);
		}
		else if (!Request.TargetLevelName.IsNone())
		{
			LevelToOpen = Request.TargetLevelName;
		}

		if (World && !LevelToOpen.IsNone())
		{
			UGameplayStatics::OpenLevel(World, LevelToOpen);
		}
		else
		{
			UE_LOG(LogTransitionScreen, Warning, TEXT("RequestTransition: no World or target level is unset; skipping OpenLevel."));
		}
	}
}

void UTransitionScreenSubsystem::SetAssetPreloader(TUniquePtr<ITransitionScreenAssetPreloader> InPreloader)
{
	AssetPreloader = MoveTemp(InPreloader);
}

void UTransitionScreenSubsystem::SetExtraGate(FTransitionScreenStateMachine::FExtraGateDelegate InGate)
{
	StateMachine.ExtraGateBeforeHideDelay = MoveTemp(InGate);
}

void UTransitionScreenSubsystem::ReevaluatePendingGate()
{
	StateMachine.Evaluate();
}

void UTransitionScreenSubsystem::HandleStateChanged(ETransitionScreenStateType OldState, ETransitionScreenStateType NewState)
{
	// Guards RequestTransition() against being re-entered from inside OnTransitionScreenHidden /
	// OnTransitionPreloadTimedOut, which this function (indirectly, via those broadcasts) drives.
	TGuardValue<bool> ReentrancyGuard(bIsHandlingStateChange, true);

	if (ActiveWidget && ActiveWidget->GetClass()->ImplementsInterface(UTransitionScreenWidget::StaticClass()))
	{
		ITransitionScreenWidget::Execute_SetLoadingText(ActiveWidget, StatusTextForState(NewState));
	}

	if (OldState == ETransitionScreenStateType::Idle && NewState == ETransitionScreenStateType::WaitingPreload)
	{
		OnTransitionBegan.Broadcast(ActiveRequest);
	}

	if (OldState == ETransitionScreenStateType::WaitingPreload && PreloadTimeoutTickerHandle.IsValid())
	{
		// Leaving WaitingPreload for any reason (normal completion or the watchdog itself forcing
		// it through) means the watchdog's job is done -- stop it so a slow-but-not-hung later
		// stage can't cause a stale, misleading "timed out" log after the transition succeeded.
		FTSTicker::GetCoreTicker().RemoveTicker(PreloadTimeoutTickerHandle);
		PreloadTimeoutTickerHandle.Reset();
	}

	if (NewState == ETransitionScreenStateType::Hidden)
	{
		HideWidget();
		// Synchronous on purpose -- see the FOnTransitionScreenHidden comment in the header.
		OnTransitionScreenHidden.Broadcast();
	}
}

void UTransitionScreenSubsystem::HandleTimerRequested(ETransitionScreenStateType ForState)
{
	switch (ForState)
	{
	case ETransitionScreenStateType::WaitingPreload:
		StartPreloadTimeoutTicker();
		break;
	case ETransitionScreenStateType::WaitingController:
		StartControllerWaitTicker();
		break;
	case ETransitionScreenStateType::WaitingWarmup:
		StartWarmupTicker();
		break;
	case ETransitionScreenStateType::WaitingHideDelay:
		StartHideDelayTicker();
		break;
	default:
		break;
	}
}

void UTransitionScreenSubsystem::HandleLocalReady()
{
	OnLocalWarmupAndAssetsReady.Broadcast();
}

void UTransitionScreenSubsystem::HandleAssetsPreloaded()
{
	StateMachine.NotifyAssetsReady();
}

void UTransitionScreenSubsystem::HandleLevelPostLoad(UWorld* LoadedWorld)
{
	if (StateMachine.GetCurrentState() != ETransitionScreenStateType::WaitingPreload)
	{
		return;
	}
	StateMachine.NotifyLevelReady();
}

void UTransitionScreenSubsystem::ShowWidget()
{
	HideWidget();

	const UTransitionScreenSettings* Settings = GetDefault<UTransitionScreenSettings>();
	const TSubclassOf<UUserWidget> WidgetClass = Settings->DefaultWidgetClass.LoadSynchronous();
	if (!WidgetClass)
	{
		UE_LOG(LogTransitionScreen, Warning, TEXT("TransitionScreenSettings::DefaultWidgetClass is unset; no widget will be shown."));
		return;
	}

	// Owned by the GameInstance (not the current World or a PlayerController) because both of those
	// are torn down by the very level load this widget is supposed to cover.
	ActiveWidget = CreateWidget<UUserWidget>(GetGameInstance(), WidgetClass);
	if (!ActiveWidget)
	{
		return;
	}

	// A plain AddToViewport() registers the widget with bAutoRemoveOnWorldRemoved = true, so
	// UGameViewportSubsystem strips it the moment the old world begins teardown -- i.e. halfway
	// through the transition. Opting out keeps it on screen across the travel; HideWidget() removes it.
	UGameViewportSubsystem* ViewportSubsystem = UGameViewportSubsystem::Get(GetWorld());
	if (!ViewportSubsystem)
	{
		return;
	}
	FGameViewportWidgetSlot Slot;
	Slot.ZOrder = 1000;
	Slot.bAutoRemoveOnWorldRemoved = false;
	ViewportSubsystem->AddWidget(ActiveWidget, Slot);
}

void UTransitionScreenSubsystem::HideWidget()
{
	if (ActiveWidget)
	{
		ActiveWidget->RemoveFromParent();
		ActiveWidget = nullptr;
	}
}

void UTransitionScreenSubsystem::StartPreloadTimeoutTicker()
{
	const float TimeoutSeconds = GetDefault<UTransitionScreenSettings>()->PreloadTimeoutSeconds;
	PreloadTimeoutTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
		[this, TimeoutSeconds](float) -> bool
		{
			UE_LOG(LogTransitionScreen, Error,
				TEXT("TransitionScreen: asset/level preload timed out after %.1fs; forcing the transition to proceed anyway."),
				TimeoutSeconds);
			OnTransitionPreloadTimedOut.Broadcast();

			// Force both -- whichever of the two hasn't actually fired yet is the one that
			// matters; re-notifying an already-true flag is a harmless no-op.
			StateMachine.NotifyAssetsReady();
			StateMachine.NotifyLevelReady();
			return false;
		}), TimeoutSeconds);
}

void UTransitionScreenSubsystem::StartControllerWaitTicker()
{
	const float TimeoutSeconds = GetDefault<UTransitionScreenSettings>()->ControllerWaitTimeoutSeconds;
	const double StartTime = FPlatformTime::Seconds();
	ControllerWaitTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
		[this, StartTime, TimeoutSeconds](float) -> bool
		{
			UWorld* World = GetWorld();
			const bool bHasController = World && World->GetFirstPlayerController() != nullptr;
			const bool bTimedOut = (FPlatformTime::Seconds() - StartTime) > TimeoutSeconds;

			if (!bHasController && !bTimedOut)
			{
				return true;
			}

			if (bTimedOut && !bHasController)
			{
				UE_LOG(LogTransitionScreen, Warning, TEXT("TransitionScreen: controller wait timed out after %.1fs, proceeding anyway."),
					TimeoutSeconds);
			}

			StateMachine.NotifyControllerReady();
			return false;
		}), 0.05f);
}

void UTransitionScreenSubsystem::StartWarmupTicker()
{
	WarmupFramesRemaining = GetDefault<UTransitionScreenSettings>()->WarmupFrameCount;
	WarmupTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
		[this](float) -> bool
		{
			if (--WarmupFramesRemaining > 0)
			{
				return true;
			}
			StateMachine.NotifyWarmupComplete();
			return false;
		}), 0.0f);
}

void UTransitionScreenSubsystem::StartHideDelayTicker()
{
	const UTransitionScreenSettings* Settings = GetDefault<UTransitionScreenSettings>();
	HideDelayTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
		[this](float) -> bool
		{
			StateMachine.NotifyHideDelayElapsed();
			return false;
		}), Settings->MinDisplayDurationSeconds);
}

void UTransitionScreenSubsystem::ClearAllTickers()
{
	if (PreloadTimeoutTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(PreloadTimeoutTickerHandle);
		PreloadTimeoutTickerHandle.Reset();
	}
	if (ControllerWaitTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(ControllerWaitTickerHandle);
		ControllerWaitTickerHandle.Reset();
	}
	if (WarmupTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(WarmupTickerHandle);
		WarmupTickerHandle.Reset();
	}
	if (HideDelayTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(HideDelayTickerHandle);
		HideDelayTickerHandle.Reset();
	}
}
