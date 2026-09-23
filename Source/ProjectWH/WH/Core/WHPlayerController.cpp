#include "WHPlayerController.h"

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
