#include "WHLobbyGameMode.h"
#include "WHLobbyPlayerController.h"
#include "WHLobbyPlayerState.h"
#include "GameFramework/GameStateBase.h"
#include "TimerManager.h"
#include "WH/Core/Session/WHSessionSubsystem.h"

AWHLobbyGameMode::AWHLobbyGameMode()
{
	PlayerControllerClass = AWHLobbyPlayerController::StaticClass();
	PlayerStateClass = AWHLobbyPlayerState::StaticClass();
	// 로비는 캐릭터 조작 없이 UI만 쓴다
	DefaultPawnClass = nullptr;
	bStartPlayersAsSpectators = true;
}

void AWHLobbyGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (!ErrorMessage.IsEmpty())
	{
		return;
	}

	if (bRunTravelStarted)
	{
		ErrorMessage = TEXT("Lobby.Departed");
		return;
	}

	const UWHSessionSubsystem* SessionSubsystem = GetGameInstance()->GetSubsystem<UWHSessionSubsystem>();
	const int32 MaxPlayers = SessionSubsystem ? SessionSubsystem->GetExpectedPlayerCount() : 3;
	if (GameState && GameState->PlayerArray.Num() >= MaxPlayers)
	{
		// UWHSessionSubsystem::HandleNetworkFailure가 이 문자열로 "방이 만석" 메시지를 띄운다
		ErrorMessage = TEXT("Lobby.Full");
	}
}

void AWHLobbyGameMode::HandleReadyChanged()
{
	if (bRunTravelStarted)
	{
		return;
	}

	int32 ReadyCount = 0;
	int32 TotalCount = 0;
	AWHLobbyPlayerState::CountReadyPlayers(this, ReadyCount, TotalCount);

	if (TotalCount > 0 && ReadyCount == TotalCount)
	{
		StartRunTravel();
	}
}

void AWHLobbyGameMode::StartRunTravel()
{
	if (RunServerAddress.IsEmpty())
	{
		UE_LOG(LogGameMode, Error, TEXT("[WHLobbyGameMode] RunServerAddress is empty. Set it in DefaultGame.ini."));
		return;
	}

	bRunTravelStarted = true;

	// 런 서버(AWHGameMode)가 파티 인원을 알아야 "전원 로딩 완료"를 판단할 수 있다
	int32 ReadyCount = 0;
	int32 PartySize = 0;
	AWHLobbyPlayerState::CountReadyPlayers(this, ReadyCount, PartySize);
	FString BaseURL = FString::Printf(TEXT("%s?PartySize=%d"), *RunServerAddress, PartySize);

	// 방장이 시드를 입력했으면 파티 전원에게 같은 시드 (이 GameMode는 방장 머신에서 돈다)
	const UWHSessionSubsystem* SessionSubsystem = GetGameInstance()->GetSubsystem<UWHSessionSubsystem>();
	if (SessionSubsystem && SessionSubsystem->GetCustomRunSeed() >= 0)
	{
		BaseURL += FString::Printf(TEXT("?Seed=%d"), SessionSubsystem->GetCustomRunSeed());
	}
	UE_LOG(LogGameMode, Log, TEXT("[WHLobbyGameMode] All ready. Sending party to run server %s"), *BaseURL);

	AWHLobbyPlayerController* HostPC = nullptr;
	FString HostTravelURL;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AWHLobbyPlayerController* LobbyPC = Cast<AWHLobbyPlayerController>(It->Get());
		if (!LobbyPC)
		{
			continue;
		}

		// 파티 자리 = 로비 입장 순서 (시드 난수를 플레이어별로 나누는 키)
		const int32 Slot = GameState->PlayerArray.IndexOfByKey(LobbyPC->PlayerState);
		const FString TravelURL = FString::Printf(TEXT("%s?Slot=%d"), *BaseURL, FMath::Max(Slot, 0));

		if (LobbyPC->IsLocalController())
		{
			HostPC = LobbyPC;
			HostTravelURL = TravelURL;
		}
		else
		{
			LobbyPC->Client_TravelToRunServer(TravelURL);
		}
	}

	if (HostPC)
	{
		TWeakObjectPtr<AWHLobbyPlayerController> WeakHostPC(HostPC);
		GetWorldTimerManager().SetTimer(HostTravelTimerHandle, [WeakHostPC, HostTravelURL]()
		{
			if (AWHLobbyPlayerController* PC = WeakHostPC.Get())
			{
				PC->Client_TravelToRunServer(HostTravelURL);
			}
		}, FMath::Max(HostTravelDelaySeconds, KINDA_SMALL_NUMBER), false);
	}
}
