#include "WHPlayerController.h"
#include "WHGameMode.h"
#include "Loading/WHLoadingSubsystem.h"

AWHPlayerController::AWHPlayerController()
{
	bShowMouseCursor = false;
}

void AWHPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		// Default to game-only input mode
		FInputModeGameOnly InputMode;
		SetInputMode(InputMode);

		if (UWHLoadingSubsystem* LoadingSubsystem = GetGameInstance()->GetSubsystem<UWHLoadingSubsystem>())
		{
			LoadingSubsystem->NotifyLocalPlayerControllerReady(this);
		}
	}
}

void AWHPlayerController::RequestSetMapVisibility(bool bVisible)
{
	if (!IsLocalController())
	{
		return;
	}

	OnMapVisibilityChanged.Broadcast(bVisible);
}

void AWHPlayerController::RequestUseQuickSlot()
{
	if (!IsLocalController())
	{
		return;
	}

	OnQuickSlotItemUsed.Broadcast();
}

void AWHPlayerController::RequestOpenQuickSlotMenu()
{
	if (!IsLocalController())
	{
		return;
	}

	OnQuickSlotMenuRequested.Broadcast();
}

void AWHPlayerController::Server_NotifyLoadingComplete_Implementation()
{
	if (AWHGameMode* WHGameMode = GetWorld()->GetAuthGameMode<AWHGameMode>())
	{
		WHGameMode->NotifyPlayerLoaded(this);
	}
}

void AWHPlayerController::Client_NotifyAllPeersReady_Implementation()
{
	if (UWHLoadingSubsystem* LoadingSubsystem = GetGameInstance()->GetSubsystem<UWHLoadingSubsystem>())
	{
		LoadingSubsystem->NotifyAllPeersReady();
	}
}

void AWHPlayerController::Server_SpectateNextTarget_Implementation()
{
	if (AWHGameMode* WHGameMode = GetWorld()->GetAuthGameMode<AWHGameMode>())
	{
		WHGameMode->CycleSpectateTarget(this);
	}
}

void AWHPlayerController::Debug_TravelToRunServer(const FString& URL)
{
	if (UWHLoadingSubsystem* LoadingSubsystem = GetGameInstance()->GetSubsystem<UWHLoadingSubsystem>())
	{
		LoadingSubsystem->ClientTravel(URL, true);
	}
}
