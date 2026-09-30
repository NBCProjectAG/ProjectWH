#include "WHLobbyPlayerController.h"
#include "WHLobbyGameMode.h"
#include "WHLobbyPlayerState.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Core/Session/WHSessionSubsystem.h"

AWHLobbyPlayerController::AWHLobbyPlayerController()
{
	// 로비는 UI만 조작하는 화면
	bShowMouseCursor = true;
}

void AWHLobbyPlayerController::RequestSetReady(bool bReady)
{
	Server_SetReady(bReady);
}

void AWHLobbyPlayerController::Server_SetReady_Implementation(bool bReady)
{
	AWHLobbyPlayerState* LobbyPS = GetPlayerState<AWHLobbyPlayerState>();
	if (!LobbyPS)
	{
		return;
	}

	LobbyPS->SetReady(bReady);

	if (AWHLobbyGameMode* LobbyGameMode = GetWorld()->GetAuthGameMode<AWHLobbyGameMode>())
	{
		LobbyGameMode->HandleReadyChanged();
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
