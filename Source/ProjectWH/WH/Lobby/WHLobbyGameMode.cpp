#include "WHLobbyGameMode.h"
#include "WHLobbyPlayerController.h"
#include "WHLobbyPlayerState.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "TimerManager.h"
#include "WH/Core/Session/WHSessionSubsystem.h"
#include "WH/Characters/WHHeroData.h"
#include "Kismet/GameplayStatics.h"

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

FString AWHLobbyGameMode::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal)
{
	if (AWHLobbyPlayerState* LobbyPS = NewPlayerController->GetPlayerState<AWHLobbyPlayerState>())
	{
		LobbyPS->SetHeroId(UWHHeroData::MakeValidHeroId(UGameplayStatics::ParseOption(Options, TEXT("Hero"))));
	}
	return Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);
}

void AWHLobbyGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);

	// 리슨서버 주인 = 방장. 방장은 준비 대신 "등반 시작"을 누르므로 늘 준비된 것으로 센다
	AWHLobbyPlayerState* LobbyPS = NewPlayer->GetPlayerState<AWHLobbyPlayerState>();
	if (LobbyPS && NewPlayer->IsLocalController())
	{
		LobbyPS->SetHost();
		LobbyPS->SetReady(true);
	}

	AdvertiseMembers();
}

void AWHLobbyGameMode::Logout(AController* Exiting)
{
	Super::Logout(Exiting);
	AdvertiseMembers(Exiting);
}

void AWHLobbyGameMode::AdvertiseMembers(const AController* Exiting)
{
	UWHSessionSubsystem* SessionSubsystem = GetGameInstance()->GetSubsystem<UWHSessionSubsystem>();
	if (!SessionSubsystem || !GameState)
	{
		return;
	}

	// PlayerArray는 입장 순서라 방장(첫 입장)이 맨 앞. 퇴장 중인 사람은 아직 배열에 남아 있다
	const APlayerState* ExitingState = Exiting ? Exiting->PlayerState.Get() : nullptr;
	TArray<FString> Names;
	for (const APlayerState* PS : GameState->PlayerArray)
	{
		if (PS && PS != ExitingState)
		{
			Names.Add(PS->GetPlayerName());
		}
	}
	SessionSubsystem->UpdateAdvertisedMembers(Names);
}

void AWHLobbyGameMode::RequestStartRun(APlayerController* Requester)
{
	const AWHLobbyPlayerState* RequesterPS = Requester ? Requester->GetPlayerState<AWHLobbyPlayerState>() : nullptr;
	if (bRunTravelStarted || !RequesterPS || !RequesterPS->IsHost())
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
	int32 ReadyCount = 0;
	int32 PartySize = 0;
	AWHLobbyPlayerState::CountReadyPlayers(this, ReadyCount, PartySize);

	// 혼자면 런 서버 없이 이 머신에서 런 맵을 연다 (AWHGameMode가 ?Solo를 보고 런을 시작)
	const bool bSolo = PartySize == 1 && !SoloRunMap.IsNull();
	const TArray<FString> Destinations = bSolo ? TArray<FString>{ SoloRunMap.GetLongPackageName() } : RunServerAddresses;
	if (Destinations.IsEmpty())
	{
		UE_LOG(LogGameMode, Error, TEXT("[WHLobbyGameMode] RunServerAddresses is empty. Set it in DefaultGame.ini."));
		return;
	}

	bRunTravelStarted = true;

	// 런 서버(AWHGameMode)가 파티 인원을 알아야 "전원 로딩 완료"를 판단할 수 있다.
	// 파티 ID로 런 서버가 이 파티만 받는다 (다른 파티는 거절 → 다음 서버).
	FString Options = FString::Printf(TEXT("?PartySize=%d?Party=%s"), PartySize, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
	if (bSolo)
	{
		Options += TEXT("?Solo");
	}

	// 각자 화면에 파티원 영웅도 나오므로 로딩화면에서 파티 전원 영웅을 미리 올리게 한다 (UWHLoadingSubsystem::ClientTravel).
	// 내 영웅은 엔진이 로그인 옵션(?Hero=)으로 따로 붙인다.
	TArray<FString> PartyHeroes;
	for (const APlayerState* PS : GameState->PlayerArray)
	{
		const AWHLobbyPlayerState* LobbyPS = Cast<AWHLobbyPlayerState>(PS);
		if (LobbyPS && LobbyPS->GetHeroId().IsValid())
		{
			PartyHeroes.AddUnique(LobbyPS->GetHeroId().PrimaryAssetName.ToString());
		}
	}
	if (!PartyHeroes.IsEmpty())
	{
		Options += FString::Printf(TEXT("?PartyHeroes=%s"), *FString::Join(PartyHeroes, TEXT(",")));
	}

	// 방장이 시드를 입력했으면 파티 전원에게 같은 시드 (이 GameMode는 방장 머신에서 돈다)
	const UWHSessionSubsystem* SessionSubsystem = GetGameInstance()->GetSubsystem<UWHSessionSubsystem>();
	if (SessionSubsystem && SessionSubsystem->GetCustomRunSeed() >= 0)
	{
		Options += FString::Printf(TEXT("?Seed=%d"), SessionSubsystem->GetCustomRunSeed());
	}
	UE_LOG(LogGameMode, Log, TEXT("[WHLobbyGameMode] All ready. Sending party to %s (%s)"),
		*FString::Join(Destinations, TEXT(", ")), *Options);

	AWHLobbyPlayerController* HostPC = nullptr;
	TArray<FString> HostTravelURLs;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AWHLobbyPlayerController* LobbyPC = Cast<AWHLobbyPlayerController>(It->Get());
		if (!LobbyPC)
		{
			continue;
		}

		// 파티 자리 = 로비 입장 순서 (시드 난수를 플레이어별로 나누는 키)
		const int32 Slot = GameState->PlayerArray.IndexOfByKey(LobbyPC->PlayerState);
		TArray<FString> TravelURLs;
		for (const FString& Address : Destinations)
		{
			TravelURLs.Add(FString::Printf(TEXT("%s%s?Slot=%d"), *Address, *Options, FMath::Max(Slot, 0)));
		}

		if (LobbyPC->IsLocalController())
		{
			HostPC = LobbyPC;
			HostTravelURLs = TravelURLs;
		}
		else
		{
			LobbyPC->Client_TravelToRunServer(TravelURLs);
		}
	}

	if (HostPC)
	{
		TWeakObjectPtr<AWHLobbyPlayerController> WeakHostPC(HostPC);
		GetWorldTimerManager().SetTimer(HostTravelTimerHandle, [WeakHostPC, HostTravelURLs]()
		{
			if (AWHLobbyPlayerController* PC = WeakHostPC.Get())
			{
				PC->Client_TravelToRunServer(HostTravelURLs);
			}
		}, FMath::Max(HostTravelDelaySeconds, KINDA_SMALL_NUMBER), false);
	}
}
