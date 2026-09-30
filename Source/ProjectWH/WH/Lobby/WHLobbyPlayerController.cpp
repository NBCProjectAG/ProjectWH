#include "WHLobbyPlayerController.h"
#include "WHLobbyGameMode.h"
#include "WHLobbyPlayerState.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Core/Session/WHSessionSubsystem.h"
#include "Blueprint/UserWidget.h"
#include "UObject/ConstructorHelpers.h"

AWHLobbyPlayerController::AWHLobbyPlayerController()
{
	// 로비는 UI만 조작하는 화면
	bShowMouseCursor = true;

	static ConstructorHelpers::FClassFinder<UUserWidget> RoomClass(TEXT("/Game/WH/UI/Lobby/WBP_WHLobbyRoom"));
	if (RoomClass.Succeeded())
	{
		RoomWidgetClass = RoomClass.Class;
	}
}

void AWHLobbyPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController() && RoomWidgetClass)
	{
		if (UUserWidget* Room = CreateWidget<UUserWidget>(this, RoomWidgetClass))
		{
			Room->AddToViewport();
			FInputModeUIOnly InputMode;
			InputMode.SetWidgetToFocus(Room->TakeWidget());
			SetInputMode(InputMode);
		}
	}
}

void AWHLobbyPlayerController::RequestSetReady(bool bReady)
{
	Server_SetReady(bReady);
}

void AWHLobbyPlayerController::Server_SetReady_Implementation(bool bReady)
{
	// 방장은 늘 준비 상태 (AWHLobbyGameMode::PostLogin)
	AWHLobbyPlayerState* LobbyPS = GetPlayerState<AWHLobbyPlayerState>();
	if (LobbyPS && !LobbyPS->IsHost())
	{
		LobbyPS->SetReady(bReady);
	}
}

void AWHLobbyPlayerController::RequestStartRun()
{
	Server_StartRun();
}

void AWHLobbyPlayerController::Server_StartRun_Implementation()
{
	if (AWHLobbyGameMode* LobbyGameMode = GetWorld()->GetAuthGameMode<AWHLobbyGameMode>())
	{
		LobbyGameMode->RequestStartRun(this);
	}
}

void AWHLobbyPlayerController::RequestLeave()
{
	UWHSessionSubsystem* SessionSubsystem = GetGameInstance()->GetSubsystem<UWHSessionSubsystem>();
	if (!SessionSubsystem)
	{
		return;
	}

	const AWHLobbyPlayerState* LobbyPS = GetPlayerState<AWHLobbyPlayerState>();
	if (LobbyPS && LobbyPS->IsHost())
	{
		SessionSubsystem->EndSession();
	}
	else
	{
		SessionSubsystem->ReturnToHub();
	}
}

void AWHLobbyPlayerController::Client_NotifySessionTerminated_Implementation(const FString& Reason)
{
	if (UWHSessionSubsystem* SessionSubsystem = GetGameInstance()->GetSubsystem<UWHSessionSubsystem>())
	{
		SessionSubsystem->NotifySessionTerminatedByHost(Reason);
	}
}

void AWHLobbyPlayerController::Client_TravelToRunServer_Implementation(const TArray<FString>& RunServerURLs)
{
	FWHLobbyReadyChangedMessageStruct Message;
	Message.bReady = true;
	AWHLobbyPlayerState::CountReadyPlayers(this, Message.ReadyCount, Message.TotalCount);
	WHMessageTags::Broadcast(this, WHMessageTags::Lobby_AllReady, Message);

	if (UWHSessionSubsystem* SessionSubsystem = GetGameInstance()->GetSubsystem<UWHSessionSubsystem>())
	{
		SessionSubsystem->TravelToRunServer(RunServerURLs);
	}
}
