/**
 * @file WHSessionSubsystem.cpp
 * @brief UWHSessionSubsystem 구현부
 */

#include "WHSessionSubsystem.h"
#include "OnlineSubsystem.h"
#include "OnlineSessionSettings.h"
#include "Online/OnlineSessionNames.h"
#include "Interfaces/OnlineIdentityInterface.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Base64.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "../Flow/WHFrontendFlowSubsystem.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Lobby/WHLobbyPlayerController.h"
#include "WH/Lobby/WHLobbyGameMode.h"
#include "WH/Core/Loading/WHLoadingSubsystem.h"

const FName UWHSessionSubsystem::LobbyLevelName(TEXT("/Game/WH/Maps/L_Lobby"));
const FName UWHSessionSubsystem::HubLevelName(TEXT("L_Hub"));
const FName UWHSessionSubsystem::MainMenuLevelName(TEXT("L_MainMenu"));

UWHSessionSubsystem::UWHSessionSubsystem()
{
}

void UWHSessionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	IOnlineSubsystem* Subsystem = IOnlineSubsystem::Get();
	if (Subsystem)
	{
		UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] OnlineSubsystem initialized (%s)"), *Subsystem->GetSubsystemName().ToString());
		SessionInterface = Subsystem->GetSessionInterface();
		if (SessionInterface.IsValid())
		{
			CreateSessionCompleteDelegateHandle = SessionInterface->AddOnCreateSessionCompleteDelegate_Handle(
				FOnCreateSessionCompleteDelegate::CreateUObject(this, &UWHSessionSubsystem::HandleCreateSessionComplete)
			);
			JoinSessionCompleteDelegateHandle = SessionInterface->AddOnJoinSessionCompleteDelegate_Handle(
				FOnJoinSessionCompleteDelegate::CreateUObject(this, &UWHSessionSubsystem::HandleJoinSessionComplete)
			);
			DestroySessionCompleteDelegateHandle = SessionInterface->AddOnDestroySessionCompleteDelegate_Handle(
				FOnDestroySessionCompleteDelegate::CreateUObject(this, &UWHSessionSubsystem::HandleDestroySessionComplete)
			);
			FindSessionsCompleteDelegateHandle = SessionInterface->AddOnFindSessionsCompleteDelegate_Handle(
				FOnFindSessionsCompleteDelegate::CreateUObject(this, &UWHSessionSubsystem::HandleFindSessionsComplete)
			);
			SessionUserInviteAcceptedDelegateHandle = SessionInterface->AddOnSessionUserInviteAcceptedDelegate_Handle(
				FOnSessionUserInviteAcceptedDelegate::CreateUObject(this, &UWHSessionSubsystem::HandleSessionUserInviteAccepted)
			);
			UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Successfully bound OnlineSession delegates"));
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("[WHSessionSubsystem] Initialize Failed: SessionInterface is null!"));
		}
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("[WHSessionSubsystem] Initialize Failed: OnlineSubsystem::Get() returned null!"));
	}

	if (GEngine)
	{
		NetworkFailureDelegateHandle = GEngine->OnNetworkFailure().AddUObject(this, &UWHSessionSubsystem::HandleNetworkFailure);
		TravelFailureDelegateHandle = GEngine->OnTravelFailure().AddUObject(this, &UWHSessionSubsystem::HandleTravelFailure);
	}
}

void UWHSessionSubsystem::Deinitialize()
{
	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Deinitializing WHSessionSubsystem..."));

	if (GEngine)
	{
		if (NetworkFailureDelegateHandle.IsValid())
		{
			GEngine->OnNetworkFailure().Remove(NetworkFailureDelegateHandle);
			NetworkFailureDelegateHandle.Reset();
		}
		if (TravelFailureDelegateHandle.IsValid())
		{
			GEngine->OnTravelFailure().Remove(TravelFailureDelegateHandle);
			TravelFailureDelegateHandle.Reset();
		}
	}

	if (SessionInterface.IsValid())
	{
		SessionInterface->ClearOnCreateSessionCompleteDelegate_Handle(CreateSessionCompleteDelegateHandle);
		SessionInterface->ClearOnJoinSessionCompleteDelegate_Handle(JoinSessionCompleteDelegateHandle);
		SessionInterface->ClearOnDestroySessionCompleteDelegate_Handle(DestroySessionCompleteDelegateHandle);
		SessionInterface->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegateHandle);
		SessionInterface->ClearOnSessionUserInviteAcceptedDelegate_Handle(SessionUserInviteAcceptedDelegateHandle);
	}

	ClearSavedLobbyData();
	Super::Deinitialize();
}

void UWHSessionSubsystem::CreateSession(const int32 NumPublicConnections, const bool bIsLANMatch)
{
	FWHCreateSessionSettingsStruct CreateSettings;
	CreateSettings.PlayerCount = FMath::Clamp(NumPublicConnections, 1, 3);
	CreateSession(CreateSettings, bIsLANMatch);
}

void UWHSessionSubsystem::CreateSession(const FWHCreateSessionSettingsStruct& Settings, const bool bIsLANMatch)
{
	FWHCreateSessionSettingsStruct CreateSettings = Settings;
	CreateSettings.RoomName = CreateSettings.RoomName.TrimStartAndEnd();
	CreateSettings.PlayerCount = FMath::Clamp(CreateSettings.PlayerCount, 1, 3);

	UE_LOG(LogTemp, Log,
		TEXT("[WHSessionSubsystem] CreateSession requested: RoomName='%s', PlayerCount=%d, FriendsOnly=%s, bIsLANMatch=%s"),
		*CreateSettings.RoomName,
		CreateSettings.PlayerCount,
		CreateSettings.bFriendsOnly ? TEXT("TRUE") : TEXT("FALSE"),
		bIsLANMatch ? TEXT("TRUE") : TEXT("FALSE"));

	ExpectedPlayerCount = CreateSettings.PlayerCount;
	CustomRunSeed = CreateSettings.bUseCustomSeed ? FMath::Max(CreateSettings.CustomSeed, 0) : -1;
	bSessionTerminationNotified = false;
	bIsJoiningSession = false;
	PendingJoinFailureMessage = FText::GetEmpty();
	SetSessionState(EWHSessionStateType::CreatingMatch);

	if (!SessionInterface.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("[WHSessionSubsystem] CreateSession Failed: SessionInterface is invalid"));
		BroadcastCreateResult(false);
		return;
	}

	// DestroySession은 비동기라 바로 CreateSession을 부르면 "세션이 이미 존재" 로 실패한다.
	// 파괴 완료 콜백(HandleDestroySessionComplete)에서 이어서 생성한다.
	FNamedOnlineSession* ExistingSession = SessionInterface->GetNamedSession(NAME_GameSession);
	if (ExistingSession)
	{
		UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Existing session found. Destroying before creating new session..."));
		PendingCreateSettings = CreateSettings;
		bPendingCreateIsLAN = bIsLANMatch;
		bCreatingPendingSessionAfterDestroy = true;
		if (!SessionInterface->DestroySession(NAME_GameSession))
		{
			bCreatingPendingSessionAfterDestroy = false;
			UE_LOG(LogTemp, Error, TEXT("[WHSessionSubsystem] CreateSession Failed: could not destroy existing session"));
			BroadcastCreateResult(false);
		}
		return;
	}

	LastSessionSettings = MakeShareable(new FOnlineSessionSettings());
	LastSessionSettings->bIsLANMatch = bIsLANMatch;
	LastSessionSettings->NumPublicConnections = CreateSettings.PlayerCount;
	LastSessionSettings->bAllowJoinInProgress = true;
	LastSessionSettings->bAllowInvites = true;
	LastSessionSettings->bShouldAdvertise = true;
	LastSessionSettings->bUsesPresence = true;
	LastSessionSettings->bAllowJoinViaPresence = true;
	LastSessionSettings->bAllowJoinViaPresenceFriendsOnly = CreateSettings.bFriendsOnly;
	LastSessionSettings->bUseLobbiesIfAvailable = true;

	// 스팀 OSS ANSI_TO_TCHAR 문제로 인한 한글 깨짐 방지를 위해 Base64 인코딩 적용
	const FString AdvertisedRoomName = CreateSettings.RoomName.IsEmpty()
		? TEXT("")
		: FString::Printf(TEXT("B64:%s"), *FBase64::Encode(CreateSettings.RoomName));
	LastSessionSettings->Set(FName(TEXT("RoomName")), AdvertisedRoomName, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	LastSessionSettings->Set(FName(TEXT("FriendsOnly")), CreateSettings.bFriendsOnly, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	LastSessionSettings->Set(FName(TEXT("ProjectName")), FString(TEXT("ProjectWH")), EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	LastSessionSettings->Set(FName(TEXT("SeedMode")), CreateSettings.bUseCustomSeed, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	LastSessionSettings->Set(FName(TEXT("Seed")), FMath::Max(CustomRunSeed, 0), EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);

	ULocalPlayer* LocalPlayer = GetGameInstance()->GetFirstGamePlayer();
	if (!LocalPlayer)
	{
		UE_LOG(LogTemp, Error, TEXT("[WHSessionSubsystem] CreateSession Failed: LocalPlayer is null"));
		BroadcastCreateResult(false);
		return;
	}

	const bool bSuccess = SessionInterface->CreateSession(LocalPlayer->GetControllerId(), NAME_GameSession, *LastSessionSettings);
	if (!bSuccess)
	{
		UE_LOG(LogTemp, Error, TEXT("[WHSessionSubsystem] CreateSession returned false immediately"));
		BroadcastCreateResult(false);
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] CreateSession request dispatched to OnlineSubsystem"));
	}
}

void UWHSessionSubsystem::NotifyJoinFailure(const FText& FailMessage, const FString& DebugReason)
{
	UE_LOG(LogTemp, Warning, TEXT("[WHSessionSubsystem] Join Failed: %s"), *DebugReason);

	bIsJoiningSession = false;
	ShowToastNotification(FailMessage);
	PendingJoinFailureMessage = FailMessage;
	SetSessionState(EWHSessionStateType::Idle);

	OnJoinFailed.Broadcast(FailMessage);
	OnJoinSessionComplete.Broadcast(false, FString());

	FWHSessionResultMessageStruct Message;
	Message.bSuccess = false;
	Message.Message = FailMessage;
	WHMessageTags::Broadcast(this, WHMessageTags::Session_JoinCompleted, Message);
}

void UWHSessionSubsystem::JoinSession(const FBlueprintSessionResult& SessionResult)
{
	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] JoinSession requested"));

	bSessionTerminationNotified = false;
	PendingJoinFailureMessage = FText::GetEmpty();

	// 1. 유효하지 않은 세션 결과 사전 검증
	if (!SessionResult.OnlineResult.IsValid())
	{
		NotifyJoinFailure(NSLOCTEXT("WHSession", "SessionNotFound", "세션을 찾을 수 없습니다."), TEXT("SessionResult is invalid"));
		return;
	}

	// 2. 세션 정원 사전 검증 (만석 차단)
	if (SessionResult.OnlineResult.Session.NumOpenPublicConnections <= 0)
	{
		NotifyJoinFailure(NSLOCTEXT("WHSession", "SessionFull", "방이 만석입니다."),
			FString::Printf(TEXT("Session is full (OpenConnections=%d)"), SessionResult.OnlineResult.Session.NumOpenPublicConnections));
		return;
	}

	bIsJoiningSession = true;
	SetSessionState(EWHSessionStateType::JoiningMatch);

	// 세션 정보 캐싱 (재접속 지원)
	CacheSessionResult(SessionResult);

	if (!SessionInterface.IsValid())
	{
		NotifyJoinFailure(NSLOCTEXT("WHSession", "SessionNotFound", "세션 인터페이스가 유효하지 않습니다."), TEXT("SessionInterface is invalid"));
		return;
	}

	ULocalPlayer* LocalPlayer = GetGameInstance()->GetFirstGamePlayer();
	if (!LocalPlayer)
	{
		NotifyJoinFailure(NSLOCTEXT("WHSession", "SessionNotFound", "로컬 플레이어를 찾을 수 없습니다."), TEXT("LocalPlayer is null"));
		return;
	}

	// 기존 세션이 있다면 먼저 파괴 후 안전하게 참가
	FNamedOnlineSession* ExistingSession = SessionInterface->GetNamedSession(NAME_GameSession);
	if (ExistingSession)
	{
		UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Existing session found before Join. Destroying old session first..."));
		PendingSessionToJoin = SessionResult;
		bJoiningPendingSessionAfterDestroy = true;
		SessionInterface->DestroySession(NAME_GameSession);
		return;
	}

	const bool bSuccess = SessionInterface->JoinSession(LocalPlayer->GetControllerId(), NAME_GameSession, SessionResult.OnlineResult);
	if (!bSuccess)
	{
		NotifyJoinFailure(NSLOCTEXT("WHSession", "SessionNotFound", "세션 참가 요청에 실패했습니다."), TEXT("JoinSession returned false immediately"));
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] JoinSession request dispatched to OnlineSubsystem"));
	}
}

void UWHSessionSubsystem::FindSessions(const int32 MaxSearchResults)
{
	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] FindSessions requested (MaxResults: %d)"), MaxSearchResults);

	if (!SessionInterface.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("[WHSessionSubsystem] FindSessions Failed: SessionInterface is invalid"));
		BroadcastFindResult(false, TArray<FWHLobbySessionEntryStruct>());
		return;
	}

	if (bFindSessionsInProgress)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[WHSessionSubsystem] FindSessions skipped: search already in progress"));
		return;
	}

	bFindSessionsInProgress = true;
	SetSessionState(EWHSessionStateType::FindingMatch);
	LastSessionSearch = MakeShareable(new FOnlineSessionSearch());
	LastSessionSearch->MaxSearchResults = FMath::Clamp(MaxSearchResults, 1, 100);
	LastSessionSearch->bIsLanQuery = false;
	LastSessionSearch->QuerySettings.Set(SEARCH_LOBBIES, true, EOnlineComparisonOp::Equals);

	ULocalPlayer* LocalPlayer = GetGameInstance()->GetFirstGamePlayer();
	if (!LocalPlayer)
	{
		bFindSessionsInProgress = false;
		UE_LOG(LogTemp, Error, TEXT("[WHSessionSubsystem] FindSessions Failed: LocalPlayer is null"));
		BroadcastFindResult(false, TArray<FWHLobbySessionEntryStruct>());
		return;
	}

	const bool bSuccess = SessionInterface->FindSessions(LocalPlayer->GetControllerId(), LastSessionSearch.ToSharedRef());
	if (!bSuccess)
	{
		bFindSessionsInProgress = false;
		UE_LOG(LogTemp, Error, TEXT("[WHSessionSubsystem] FindSessions returned false immediately"));
		BroadcastFindResult(false, TArray<FWHLobbySessionEntryStruct>());
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] FindSessions request dispatched to OnlineSubsystem"));
	}
}

void UWHSessionSubsystem::DestroySession()
{
	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] DestroySession requested"));

	if (!SessionInterface.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("[WHSessionSubsystem] DestroySession Failed: SessionInterface is invalid"));
		OnDestroySessionComplete.Broadcast(false);
		ResumePendingAfterDestroy();
		return;
	}

	const bool bSuccess = SessionInterface->DestroySession(NAME_GameSession);
	if (!bSuccess)
	{
		UE_LOG(LogTemp, Error, TEXT("[WHSessionSubsystem] DestroySession returned false immediately"));
		OnDestroySessionComplete.Broadcast(false);
		ResumePendingAfterDestroy();
	}
}

void UWHSessionSubsystem::ResumePendingAfterDestroy()
{
	if (bPendingRunServerTravel)
	{
		bPendingRunServerTravel = false;
		PerformTravelToRunServer();
		return;
	}

	if (PendingReturnDestination == EWHPendingReturnDestination::Hub)
	{
		PerformReturnToHub();
	}
	else if (PendingReturnDestination == EWHPendingReturnDestination::MainMenu)
	{
		PerformReturnToMainMenu();
	}
}

void UWHSessionSubsystem::TravelToRunServer(const TArray<FString>& InRunServerURLs)
{
	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] TravelToRunServer requested: %d server(s)"), InRunServerURLs.Num());
	if (InRunServerURLs.IsEmpty())
	{
		return;
	}
	SetSessionState(EWHSessionStateType::AllReady);
	RunServerURLs = InRunServerURLs;
	RunServerURLIndex = 0;

	// 리슨서버 로비 세션을 그대로 두면 Steam에 계속 광고돼서, 이미 떠난 방에 누가 참가를 시도하게 된다.
	if (SessionInterface.IsValid() && SessionInterface->GetNamedSession(NAME_GameSession))
	{
		bPendingRunServerTravel = true;
		DestroySession();
	}
	else
	{
		PerformTravelToRunServer();
	}
}

bool UWHSessionSubsystem::StartSoloRun()
{
	const TSoftObjectPtr<UWorld>& SoloRunMap = GetDefault<AWHLobbyGameMode>()->GetSoloRunMap();
	if (SoloRunMap.IsNull())
	{
		UE_LOG(LogTemp, Error, TEXT("[WHSessionSubsystem] StartSoloRun failed: SoloRunMap is empty (DefaultGame.ini [/Script/ProjectWH.WHLobbyGameMode])"));
		return false;
	}

	// AWHLobbyGameMode::StartRunTravel이 혼자 출발할 때 만드는 URL과 같은 모양 (파티 ID, 인원, ?Solo, 로딩화면 프리로드용 영웅, 자리 0)
	FString URL = FString::Printf(TEXT("%s?PartySize=1?Party=%s?Solo"),
		*SoloRunMap.GetLongPackageName(), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
	const UWHFrontendFlowSubsystem* FrontendFlow = GetGameInstance()->GetSubsystem<UWHFrontendFlowSubsystem>();
	const FPrimaryAssetId HeroId = FrontendFlow ? FrontendFlow->GetSelectedHeroId() : FPrimaryAssetId();
	if (HeroId.IsValid())
	{
		URL += FString::Printf(TEXT("?PartyHeroes=%s"), *HeroId.PrimaryAssetName.ToString());
	}
	if (CustomRunSeed >= 0)
	{
		URL += FString::Printf(TEXT("?Seed=%d"), CustomRunSeed);
	}
	URL += TEXT("?Slot=0");

	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] StartSoloRun: %s"), *URL);
	TravelToRunServer({ URL });
	return true;
}

void UWHSessionSubsystem::PerformTravelToRunServer()
{
	const FString& URL = RunServerURLs[RunServerURLIndex];
	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] ClientTravel to run server: %s"), *URL);
	GetGameInstance()->GetSubsystem<UWHLoadingSubsystem>()->ClientTravel(URL, true);
}

bool UWHSessionSubsystem::TryNextRunServer()
{
	if (RunServerURLIndex + 1 >= RunServerURLs.Num())
	{
		return false;
	}
	++RunServerURLIndex;
	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Run server busy. Trying next: %s"), *RunServerURLs[RunServerURLIndex]);

	// 로딩화면(피어 게이트 포함)은 첫 시도 때 뜬 그대로 두고 이동만 다시 한다.
	// 실패 콜백 안에서 바로 이동하면 엔진이 이어서 대기 중인 접속을 정리하므로 다음 틱에.
	const FString URL = RunServerURLs[RunServerURLIndex];
	GetGameInstance()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, URL]()
	{
		if (APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController())
		{
			PC->ClientTravel(URL, ETravelType::TRAVEL_Absolute);
		}
	}));
	return true;
}

int32 UWHSessionSubsystem::GetCurrentSessionMaxPlayers() const
{
	const FNamedOnlineSession* Session = SessionInterface.IsValid() ? SessionInterface->GetNamedSession(NAME_GameSession) : nullptr;
	return Session ? Session->SessionSettings.NumPublicConnections : ExpectedPlayerCount;
}

void UWHSessionSubsystem::UpdateAdvertisedMembers(const TArray<FString>& MemberNames)
{
	FNamedOnlineSession* Session = SessionInterface.IsValid() ? SessionInterface->GetNamedSession(NAME_GameSession) : nullptr;
	if (!Session)
	{
		return;
	}

	// 방 이름처럼 Base64 (스팀 OSS 한글 깨짐)
	FOnlineSessionSettings Settings = Session->SessionSettings;
	Settings.Set(FName(TEXT("Members")), FBase64::Encode(FString::Join(MemberNames, TEXT("\n"))), EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	SessionInterface->UpdateSession(NAME_GameSession, Settings, true);
}

void UWHSessionSubsystem::EndSession()
{
	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] EndSession requested by Host"));
	BroadcastSessionTerminatedToClients(TEXT("Host has ended the session."));
	ReturnToHub();
}

void UWHSessionSubsystem::ReturnToHub()
{
	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] ReturnToHub requested"));
	PendingReturnDestination = EWHPendingReturnDestination::Hub;

	if (SessionInterface.IsValid() && SessionInterface->GetNamedSession(NAME_GameSession))
	{
		DestroySession();
	}
	else
	{
		PerformReturnToHub();
	}
}

void UWHSessionSubsystem::ReturnToMainMenu()
{
	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] ReturnToMainMenu requested"));
	PendingReturnDestination = EWHPendingReturnDestination::MainMenu;

	if (SessionInterface.IsValid() && SessionInterface->GetNamedSession(NAME_GameSession))
	{
		DestroySession();
	}
	else
	{
		PerformReturnToMainMenu();
	}
}

void UWHSessionSubsystem::PerformReturnToHub()
{
	PendingReturnDestination = EWHPendingReturnDestination::None;
	bSessionTerminationNotified = false;
	bIsJoiningSession = false;
	SetSessionState(EWHSessionStateType::Idle);

	UWorld* World = GetWorld();
	const FString CurrentMapName = World ? World->GetMapName() : FString();

	if (CurrentMapName.Contains(HubLevelName.ToString()))
	{
		UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Already in Hub level (%s)."), *CurrentMapName);
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Opening Hub level: %s"), *HubLevelName.ToString());
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UWHFrontendFlowSubsystem* FrontendFlow = GI->GetSubsystem<UWHFrontendFlowSubsystem>())
		{
			FrontendFlow->ReturnToHub();
			return;
		}
	}

	if (World)
	{
		UGameplayStatics::OpenLevel(World, HubLevelName);
	}
	else
	{
		UGameplayStatics::OpenLevel(this, HubLevelName);
	}
}

void UWHSessionSubsystem::PerformReturnToMainMenu()
{
	PendingReturnDestination = EWHPendingReturnDestination::None;
	bSessionTerminationNotified = false;
	bIsJoiningSession = false;
	SetSessionState(EWHSessionStateType::Idle);

	UWorld* World = GetWorld();
	const FString CurrentMapName = World ? World->GetMapName() : FString();

	if (CurrentMapName.Contains(MainMenuLevelName.ToString()))
	{
		UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Already in MainMenu level (%s)."), *CurrentMapName);
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Opening MainMenu level: %s"), *MainMenuLevelName.ToString());
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UWHFrontendFlowSubsystem* FrontendFlow = GI->GetSubsystem<UWHFrontendFlowSubsystem>())
		{
			FrontendFlow->ReturnToMainMenu();
			return;
		}
	}

	if (World)
	{
		UGameplayStatics::OpenLevel(World, MainMenuLevelName);
	}
	else
	{
		UGameplayStatics::OpenLevel(this, MainMenuLevelName);
	}
}

void UWHSessionSubsystem::NotifySessionTerminatedByHost(const FString& Reason)
{
	if (bSessionTerminationNotified)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[WHSessionSubsystem] NotifySessionTerminatedByHost skipped: Already notified (Reason: %s)"), *Reason);
		return;
	}
	bSessionTerminationNotified = true;

	UE_LOG(LogTemp, Warning, TEXT("[WHSessionSubsystem] NotifySessionTerminatedByHost: %s"), *Reason);
	OnSessionTerminatedByHost.Broadcast(Reason);

	FWHSessionResultMessageStruct Message;
	Message.bSuccess = false;
	Message.Message = FText::FromString(Reason);
	WHMessageTags::Broadcast(this, WHMessageTags::Session_Terminated, Message);

	if (PendingJoinFailureMessage.IsEmpty())
	{
		PendingJoinFailureMessage = FText::FromString(Reason);
	}

	ReturnToHub();
}

void UWHSessionSubsystem::BroadcastSessionTerminatedToClients(const FString& Reason)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client)
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Host ended session. Reason: %s"), *Reason);

	// 원격 클라이언트가 단순 네트워크 단절(NetworkFailure)이 아니라 "방장에 의한 정상 종료"로 처리하도록 사유를 먼저 전달.
	// 호스트 본인(로컬 컨트롤러)은 제외 — 호스트는 EndSession()에서 직접 Hub로 복귀한다.
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		AWHLobbyPlayerController* LobbyPC = Cast<AWHLobbyPlayerController>(It->Get());
		if (LobbyPC && !LobbyPC->IsLocalController())
		{
			LobbyPC->Client_NotifySessionTerminated(Reason);
		}
	}
}

void UWHSessionSubsystem::HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	const FWorldContext* Context = nullptr;
	if (GEngine)
	{
		Context = World ? GEngine->GetWorldContextFromWorld(World)
						: GEngine->GetWorldContextFromPendingNetGameNetDriver(NetDriver);
	}

	if (Context)
	{
		if (Context->OwningGameInstance != GetGameInstance())
		{
			return;
		}
	}
	else if (World && World != GetWorld())
	{
		return;
	}

	// 방장(서버)은 클라이언트용 연결 끊김 처리 대상이 아님
	if (World && World->GetNetMode() != NM_Client)
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("[WHSessionSubsystem] HandleNetworkFailure: Type=%d, Error='%s'"),
		static_cast<int32>(FailureType), *ErrorString);

	// 0. 런 서버가 다른 파티를 받고 있음 (AWHGameMode::PreLogin) → 다음 서버, 없으면 허브로
	if (ErrorString.Contains(TEXT("Run.Busy")))
	{
		if (!TryNextRunServer())
		{
			NotifyJoinFailure(NSLOCTEXT("WHSession", "NoFreeRunServer", "빈 게임 서버가 없습니다. 잠시 후 다시 시도해 주세요."), ErrorString);
			ReturnToHub();
		}
		return;
	}

	const bool bIsLobbyFull = ErrorString.Contains(TEXT("Lobby.Full"));

	// 1. 정원 초과이거나 세션 연결 시도 중 발생한 네트워크 실패
	if (bIsLobbyFull || bIsJoiningSession || FailureType == ENetworkFailure::PendingConnectionFailure)
	{
		const FText FailMessage = bIsLobbyFull
			? NSLOCTEXT("WHSession", "SessionFull", "방이 만석입니다.")
			: NSLOCTEXT("WHSession", "ConnectionFailed", "세션 연결에 실패했습니다.");

		NotifyJoinFailure(FailMessage, ErrorString);
		ReturnToHub();
		return;
	}

	// 2. 이미 참가 실패 메시지가 설정되어 있다면 덮어쓰지 않음
	if (!PendingJoinFailureMessage.IsEmpty())
	{
		UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] HandleNetworkFailure: Already handled pending failure message '%s'."),
			*PendingJoinFailureMessage.ToString());
		return;
	}

	// 3. 정상 접속해 있던 상태에서 방장과의 연결이 끊겼을 때
	const FText HostLostMessage = NSLOCTEXT("WHSession", "HostLost", "방장과의 연결이 끊어졌습니다.");
	PendingJoinFailureMessage = HostLostMessage;
	NotifySessionTerminatedByHost(HostLostMessage.ToString());
}

void UWHSessionSubsystem::HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString)
{
	const FWorldContext* Context = GEngine && World ? GEngine->GetWorldContextFromWorld(World) : nullptr;
	if (Context)
	{
		if (Context->OwningGameInstance != GetGameInstance())
		{
			return;
		}
	}
	else if (World && World != GetWorld())
	{
		return;
	}

	if (World && World->GetNetMode() != NM_Client)
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("[WHSessionSubsystem] HandleTravelFailure: Type=%d, Error='%s'"),
		static_cast<int32>(FailureType), *ErrorString);

	if (bIsJoiningSession)
	{
		const bool bIsLobbyFull = ErrorString.Contains(TEXT("Lobby.Full"));
		const FText FailMessage = bIsLobbyFull
			? NSLOCTEXT("WHSession", "SessionFull", "방이 만석입니다.")
			: NSLOCTEXT("WHSession", "TravelFailed", "방으로 이동하는 도중 문제가 발생했습니다.");

		NotifyJoinFailure(FailMessage, ErrorString);
	}
}

bool UWHSessionSubsystem::SendSessionInviteToFriend(const FString& FriendUniqueNetIdStr)
{
	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] SendSessionInviteToFriend: FriendNetId='%s'"), *FriendUniqueNetIdStr);

	if (!SessionInterface.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("[WHSessionSubsystem] SendSessionInviteToFriend Failed: SessionInterface is invalid"));
		return false;
	}

	FNamedOnlineSession* Session = SessionInterface->GetNamedSession(NAME_GameSession);
	if (Session && Session->NumOpenPublicConnections <= 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHSessionSubsystem] SendSessionInviteToFriend Rejected: No open connections remaining in session!"));
		return false;
	}

	ULocalPlayer* LocalPlayer = GetGameInstance()->GetFirstGamePlayer();
	if (!LocalPlayer)
	{
		UE_LOG(LogTemp, Error, TEXT("[WHSessionSubsystem] SendSessionInviteToFriend Failed: LocalPlayer is null"));
		return false;
	}

	IOnlineSubsystem* Subsystem = IOnlineSubsystem::Get();
	if (!Subsystem)
	{
		UE_LOG(LogTemp, Error, TEXT("[WHSessionSubsystem] SendSessionInviteToFriend Failed: OnlineSubsystem is null"));
		return false;
	}

	IOnlineIdentityPtr IdentityInterface = Subsystem->GetIdentityInterface();
	if (!IdentityInterface.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("[WHSessionSubsystem] SendSessionInviteToFriend Failed: IdentityInterface is invalid"));
		return false;
	}

	FUniqueNetIdPtr FriendNetId = IdentityInterface->CreateUniquePlayerId(FriendUniqueNetIdStr);
	if (!FriendNetId.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHSessionSubsystem] SendSessionInviteToFriend Failed: Invalid FriendNetId '%s'"), *FriendUniqueNetIdStr);
		return false;
	}

	const bool bSuccess = SessionInterface->SendSessionInviteToFriend(LocalPlayer->GetControllerId(), NAME_GameSession, *FriendNetId);
	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] SendSessionInviteToFriend result: %s"), bSuccess ? TEXT("TRUE") : TEXT("FALSE"));
	return bSuccess;
}

void UWHSessionSubsystem::HandleCreateSessionComplete(FName SessionName, bool bWasSuccessful)
{
	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] HandleCreateSessionComplete - Session: %s, Success: %s"),
		*SessionName.ToString(), bWasSuccessful ? TEXT("TRUE") : TEXT("FALSE"));

	if (bWasSuccessful)
	{
		SetSessionState(EWHSessionStateType::InMatch);

		if (UWorld* World = GetWorld())
		{
			// L_Lobby 맵의 WorldSettings를 건드리지 않도록 로비 GameMode는 URL 옵션으로 지정한다 (URL이 WorldSettings보다 우선).
			const FString LobbyURL = FString::Printf(TEXT("%s?listen?game=%s"),
				*LobbyLevelName.ToString(), *AWHLobbyGameMode::StaticClass()->GetPathName());
			UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Host ServerTravel to Lobby level: %s"), *LobbyURL);
			GetGameInstance()->GetSubsystem<UWHLoadingSubsystem>()->ServerTravel(LobbyURL);
		}
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("[WHSessionSubsystem] CreateSession failed on OnlineSubsystem"));
	}

	BroadcastCreateResult(bWasSuccessful);
}

void UWHSessionSubsystem::HandleJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result)
{
	FString ConnectString;
	const bool bSuccess = (Result == EOnJoinSessionCompleteResult::Success);

	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] HandleJoinSessionComplete - Session: %s, Result: %d (Success: %s)"),
		*SessionName.ToString(), static_cast<int32>(Result), bSuccess ? TEXT("TRUE") : TEXT("FALSE"));

	if (bSuccess && SessionInterface.IsValid())
	{
		if (SessionInterface->GetResolvedConnectString(SessionName, ConnectString))
		{
			UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Join Session Success! ClientTravel to: %s"), *ConnectString);
			GetGameInstance()->GetSubsystem<UWHLoadingSubsystem>()->ClientTravel(ConnectString, false);
			SetSessionState(EWHSessionStateType::InMatch);
			OnJoinSessionComplete.Broadcast(true, ConnectString);

			FWHSessionResultMessageStruct Message;
			Message.bSuccess = true;
			WHMessageTags::Broadcast(this, WHMessageTags::Session_JoinCompleted, Message);
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("[WHSessionSubsystem] GetResolvedConnectString failed for session %s"), *SessionName.ToString());
			NotifyJoinFailure(NSLOCTEXT("WHSession", "ConnectFailed", "연결 주소를 가져오지 못했습니다."), TEXT("GetResolvedConnectString failed"));
		}
	}
	else
	{
		const FText FailMessage = (Result == EOnJoinSessionCompleteResult::SessionIsFull)
			? NSLOCTEXT("WHSession", "SessionFull", "방이 만석입니다.")
			: NSLOCTEXT("WHSession", "JoinFailed", "세션 참가에 실패했습니다.");

		NotifyJoinFailure(FailMessage, FString::Printf(TEXT("OnlineSubsystem Join failed: %d"), static_cast<int32>(Result)));
	}
}

void UWHSessionSubsystem::HandleDestroySessionComplete(FName SessionName, bool bWasSuccessful)
{
	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] HandleDestroySessionComplete - Session: %s, Success: %s"),
		*SessionName.ToString(), bWasSuccessful ? TEXT("TRUE") : TEXT("FALSE"));

	if (bJoiningPendingSessionAfterDestroy)
	{
		bJoiningPendingSessionAfterDestroy = false;
		UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Old session destroyed. Now joining pending session..."));
		JoinSession(PendingSessionToJoin);
		return;
	}

	if (bCreatingPendingSessionAfterDestroy)
	{
		bCreatingPendingSessionAfterDestroy = false;
		UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Old session destroyed. Now creating pending session..."));
		CreateSession(PendingCreateSettings, bPendingCreateIsLAN);
		return;
	}

	OnDestroySessionComplete.Broadcast(bWasSuccessful);
	ResumePendingAfterDestroy();
}

void UWHSessionSubsystem::HandleFindSessionsComplete(const bool bWasSuccessful)
{
	bFindSessionsInProgress = false;

	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] HandleFindSessionsComplete - Success: %s"),
		bWasSuccessful ? TEXT("TRUE") : TEXT("FALSE"));

	TArray<FWHLobbySessionEntryStruct> Entries;

	if (bWasSuccessful && LastSessionSearch.IsValid())
	{
		UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Search completed. Found %d raw session results."),
			LastSessionSearch->SearchResults.Num());

		for (const FOnlineSessionSearchResult& Result : LastSessionSearch->SearchResults)
		{
			if (!Result.IsValid())
			{
				continue;
			}

			// 0. 프로젝트 식별 태그 확인 (Spacewar 480 환경에서 다른 프로젝트 세션 필터링)
			FString ProjectName;
			if (!Result.Session.SessionSettings.Get(FName(TEXT("ProjectName")), ProjectName) || ProjectName != TEXT("ProjectWH"))
			{
				continue;
			}

			// 1. 친구 전용 방인지 확인
			bool bFriendsOnly = false;
			Result.Session.SessionSettings.Get(FName(TEXT("FriendsOnly")), bFriendsOnly);
			if (bFriendsOnly)
			{
				UE_LOG(LogTemp, Verbose, TEXT("[WHSessionSubsystem] Skipping session '%s': Friends-only"), *Result.GetSessionIdStr());
				continue;
			}

			FWHLobbySessionEntryStruct Entry;

			// 2. 방 이름 추출 (Base64 디코딩 복원)
			FString ExtractedRoomName;
			if (Result.Session.SessionSettings.Get(FName(TEXT("RoomName")), ExtractedRoomName) && !ExtractedRoomName.IsEmpty())
			{
				if (ExtractedRoomName.StartsWith(TEXT("B64:")))
				{
					FString DecodedRoomName;
					if (FBase64::Decode(ExtractedRoomName.RightChop(4), DecodedRoomName))
					{
						ExtractedRoomName = DecodedRoomName;
					}
				}
				Entry.RoomName = ExtractedRoomName;
			}
			else
			{
				Entry.RoomName = Result.Session.OwningUserName.IsEmpty()
					? TEXT("파티")
					: FString::Printf(TEXT("%s의 파티"), *Result.Session.OwningUserName);
			}

			// 파티원 이름 (방장이 로비에서 갱신, Base64). 아직 광고 전이면 방장 이름만
			FString EncodedMembers;
			FString DecodedMembers;
			if (Result.Session.SessionSettings.Get(FName(TEXT("Members")), EncodedMembers)
				&& FBase64::Decode(EncodedMembers, DecodedMembers))
			{
				DecodedMembers.ParseIntoArray(Entry.MemberNames, TEXT("\n"));
			}
			if (Entry.MemberNames.IsEmpty() && !Result.Session.OwningUserName.IsEmpty())
			{
				Entry.MemberNames.Add(Result.Session.OwningUserName);
			}
			Result.Session.SessionSettings.Get(FName(TEXT("SeedMode")), Entry.bCustomSeed);
			Result.Session.SessionSettings.Get(FName(TEXT("Seed")), Entry.SeedValue);

			// 3. 맵 이름 추출
			FString ExtractedMapName;
			if (Result.Session.SessionSettings.Get(FName(TEXT("MapName")), ExtractedMapName))
			{
				Entry.MapName = ExtractedMapName;
			}

			// 4. 인원수 계산
			Entry.MaxPlayers = Result.Session.SessionSettings.NumPublicConnections;
			Entry.CurrentPlayers = Entry.MaxPlayers - Result.Session.NumOpenPublicConnections;
			Entry.CurrentPlayers = FMath::Clamp(Entry.CurrentPlayers, 1, Entry.MaxPlayers);

			// 5. 세션 결과 객체 저장
			Entry.SessionResult.OnlineResult = Result;

			Entries.Add(Entry);

			UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Found Room: '%s' (%d/%d), Host: %s, Ping: %dms"),
				*Entry.RoomName, Entry.CurrentPlayers, Entry.MaxPlayers, *Result.Session.OwningUserName, Result.PingInMs);
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHSessionSubsystem] FindSessions failed or search object was invalid."));
	}

	BroadcastFindResult(bWasSuccessful, Entries);
}

void UWHSessionSubsystem::HandleSessionUserInviteAccepted(const bool bWasSuccessful, const int32 ControllerId, FUniqueNetIdPtr UserId, const FOnlineSessionSearchResult& InviteResult)
{
	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] HandleSessionUserInviteAccepted - Success: %s, ControllerId: %d"),
		bWasSuccessful ? TEXT("TRUE") : TEXT("FALSE"), ControllerId);

	FBlueprintSessionResult Result;
	Result.OnlineResult = InviteResult;
	OnSessionInviteAccepted.Broadcast(bWasSuccessful, Result);

	if (bWasSuccessful)
	{
		UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Session invite accepted! Automatically joining session..."));
		JoinSession(Result);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHSessionSubsystem] Session invite accepted callback indicated failure"));
	}
}

void UWHSessionSubsystem::SaveLobbyPlayerData(const FString& UniqueNetId, const FString& PlayerName, int32 InSlotIndex)
{
	if (UniqueNetId.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHSessionSubsystem] SaveLobbyPlayerData Warning: UniqueNetId is empty for '%s'"), *PlayerName);
		return;
	}

	const FWHLobbySavedPlayerDataStruct Data(UniqueNetId, PlayerName, InSlotIndex);
	SavedLobbyPlayers.Add(UniqueNetId, Data);

	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Saved Lobby Player Data: UniqueId='%s', Name='%s', SlotIndex=%d"),
		*UniqueNetId, *PlayerName, InSlotIndex);
}

bool UWHSessionSubsystem::GetSavedLobbyPlayerData(const FString& UniqueNetId, FString& OutPlayerName, int32& OutSlotIndex) const
{
	if (UniqueNetId.IsEmpty())
	{
		return false;
	}

	if (const FWHLobbySavedPlayerDataStruct* FoundData = SavedLobbyPlayers.Find(UniqueNetId))
	{
		OutPlayerName = FoundData->PlayerName;
		OutSlotIndex = FoundData->SlotIndex;
		return true;
	}

	return false;
}

void UWHSessionSubsystem::ClearSavedLobbyData()
{
	SavedLobbyPlayers.Empty();
	ExpectedPlayerCount = 3;
	bIsJoiningSession = false;
	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Cleared Saved Lobby Player Data"));
}

bool UWHSessionSubsystem::IsLobbyFull() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GS = World ? World->GetGameState() : nullptr;
	if (!GS)
	{
		return false;
	}

	const int32 MaxPlayers = (ExpectedPlayerCount > 0) ? ExpectedPlayerCount : 3;
	return GS->PlayerArray.Num() >= MaxPlayers;
}

void UWHSessionSubsystem::CacheSessionResult(const FBlueprintSessionResult& SessionResult)
{
	CachedLastSessionResult = SessionResult;
	bHasCachedSession = SessionResult.OnlineResult.IsValid();
	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Cached Last Session Result: Valid=%s, Ping=%d ms"),
		bHasCachedSession ? TEXT("TRUE") : TEXT("FALSE"), SessionResult.OnlineResult.PingInMs);
}

void UWHSessionSubsystem::RejoinLastSession()
{
	if (!bHasCachedSession || !CachedLastSessionResult.OnlineResult.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHSessionSubsystem] RejoinLastSession Failed: No valid cached session found!"));
		OnJoinSessionComplete.Broadcast(false, FString());
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Rejoining cached session directly..."));
	JoinSession(CachedLastSessionResult);
}

void UWHSessionSubsystem::ClearCachedSession()
{
	CachedLastSessionResult = FBlueprintSessionResult();
	bHasCachedSession = false;
	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Cleared Cached Session"));
}

void UWHSessionSubsystem::ShowToastNotification(const FText& InMessage, float Duration, APlayerController* PC)
{
	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] Notification: '%s' (Duration: %.1fs)"), *InMessage.ToString(), Duration);

	// 실제 토스트 위젯은 UI 쪽이 이 채널을 구독해서 띄운다.
	// 보류 메시지(PendingJoinFailureMessage)는 여기서 건드리지 않는다 — CheckAndShowPendingJoinFailure가 비운 걸 다시 채우게 됨.
	FWHSessionResultMessageStruct Message;
	Message.bSuccess = false;
	Message.Message = InMessage;
	WHMessageTags::Broadcast(this, WHMessageTags::Session_ToastRequested, Message);
}

void UWHSessionSubsystem::SetSessionState(EWHSessionStateType NewState)
{
	if (SessionState == NewState)
	{
		return;
	}

	FWHSessionStateChangedMessageStruct Message;
	Message.PreviousState = SessionState;
	Message.NewState = NewState;
	SessionState = NewState;

	UE_LOG(LogTemp, Log, TEXT("[WHSessionSubsystem] SessionState %d -> %d"), static_cast<int32>(Message.PreviousState), static_cast<int32>(NewState));
	WHMessageTags::Broadcast(this, WHMessageTags::Session_StateChanged, Message);
}

void UWHSessionSubsystem::BroadcastCreateResult(bool bWasSuccessful)
{
	if (!bWasSuccessful)
	{
		SetSessionState(EWHSessionStateType::Idle);
	}

	OnCreateSessionComplete.Broadcast(bWasSuccessful);

	FWHSessionResultMessageStruct Message;
	Message.bSuccess = bWasSuccessful;
	if (!bWasSuccessful)
	{
		Message.Message = NSLOCTEXT("WHSession", "CreateFailed", "방 생성에 실패했습니다.");
	}
	WHMessageTags::Broadcast(this, WHMessageTags::Session_CreateCompleted, Message);
}

void UWHSessionSubsystem::BroadcastFindResult(bool bWasSuccessful, const TArray<FWHLobbySessionEntryStruct>& Entries)
{
	if (SessionState == EWHSessionStateType::FindingMatch)
	{
		SetSessionState(EWHSessionStateType::Idle);
	}

	OnFindSessionsComplete.Broadcast(bWasSuccessful, Entries);

	FWHSessionFindCompletedMessageStruct Message;
	Message.bSuccess = bWasSuccessful;
	Message.Results = Entries;
	WHMessageTags::Broadcast(this, WHMessageTags::Session_FindCompleted, Message);
}

void UWHSessionSubsystem::CheckAndShowPendingJoinFailure(APlayerController* PC)
{
	if (!PendingJoinFailureMessage.IsEmpty())
	{
		const FText MsgToShow = PendingJoinFailureMessage;
		PendingJoinFailureMessage = FText::GetEmpty();
		ShowToastNotification(MsgToShow, 3.0f, PC);
	}
}
