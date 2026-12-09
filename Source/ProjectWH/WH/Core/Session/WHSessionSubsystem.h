/**
 * @file WHSessionSubsystem.h
 * @brief 스팀/온라인 세션 관리 및 협동 파티(1~3인) 데이터 보존 서브시스템 정의
 *        ProjectKC의 KCSessionSubsystem 구조를 기반으로 PvP 팀/슬롯 및 대전 전용 로직을 제거하고 협동 3인에 최적화하여 이식.
 */

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "FindSessionsCallbackProxy.h"
#include "WHSessionTypes.h"
#include "WHSessionSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnWHCreateSessionCompleteDelegate, bool, bWasSuccessful);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnWHJoinSessionCompleteDelegate, bool, bWasSuccessful, const FString&, ConnectString);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnWHDestroySessionCompleteDelegate, bool, bWasSuccessful);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnWHSessionInviteAcceptedDelegate, bool, bWasSuccessful, const FBlueprintSessionResult&, SessionToJoin);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnWHSessionTerminatedByHostDelegate, const FString&, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnWHJoinFailedDelegate, const FText&, FailureReason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnWHFindSessionsCompleteDelegate, bool, bWasSuccessful, const TArray<FWHLobbySessionEntryStruct>&, SearchResults);

/**
 * @brief 세션 관리(생성/검색/참가/파괴/초대) 및 로비-인게임 플레이어 슬롯 정보 보존을 전담하는 서브시스템.
 */
UCLASS()
class PROJECTWH_API UWHSessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	UWHSessionSubsystem();

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** 세션 생성 */
	UFUNCTION(BlueprintCallable, Category = "WH|Session")
	void CreateSession(int32 NumPublicConnections = 3, bool bIsLANMatch = false);

	/** 방 생성 설정값을 적용해 세션 생성. C++ 오버로드 */
	void CreateSession(const FWHCreateSessionSettingsStruct& Settings, bool bIsLANMatch = false);

	/** 세션 참가 (FBlueprintSessionResult 이용) */
	UFUNCTION(BlueprintCallable, Category = "WH|Session")
	void JoinSession(const FBlueprintSessionResult& SessionResult);

	/**
	 * @brief 현재 열려있는 공개 세션(방) 목록을 검색합니다.
	 * @param MaxSearchResults 최대 검색할 세션 수
	 */
	UFUNCTION(BlueprintCallable, Category = "WH|Session")
	void FindSessions(int32 MaxSearchResults = 50);

	/** 현재 세션 파괴 */
	UFUNCTION(BlueprintCallable, Category = "WH|Session")
	void DestroySession();

	/**
	 * @brief 방장 권한으로 현재 세션을 종료하고 모든 플레이어를 복귀시킵니다.
	 */
	UFUNCTION(BlueprintCallable, Category = "WH|Session")
	void EndSession();

	/**
	 * @brief 세션을 정리하고 Hub 레벨(L_Hub)로 이동합니다.
	 */
	UFUNCTION(BlueprintCallable, Category = "WH|Session")
	void ReturnToHub();

	/**
	 * @brief 세션을 정리하고 메인 메뉴 레벨(L_MainMenu)로 이동합니다.
	 */
	UFUNCTION(BlueprintCallable, Category = "WH|Session")
	void ReturnToMainMenu();

	/**
	 * @brief 외부(RPC 또는 NetworkFailure)에서 호출하여 '방장이 세션을 종료했음'을 알리는 함수
	 */
	UFUNCTION(BlueprintCallable, Category = "WH|Session")
	void NotifySessionTerminatedByHost(const FString& Reason = TEXT("Host has terminated the session."));

	/**
	 * @brief L_Lobby 전원 레디 후 런 데디서버로 이동. AWHLobbyPlayerController의 Client RPC가 호출.
	 *        Steam 세션(로비 광고)을 먼저 정리한 뒤 첫 URL로 ClientTravel 한다.
	 *        서버가 다른 파티를 받고 있어 거절(Run.Busy)하면 다음 URL로 간다.
	 */
	void TravelToRunServer(const TArray<FString>& InRunServerURLs);

	/**
	 * 로비 없이 허브에서 바로 솔로 런 (솔로 출시용, 허브 비석의 등반 확인창이 호출).
	 * 로비가 혼자 출발할 때와 같은 URL로 SoloRunMap(WHLobbyGameMode 설정)을 연다. 맵이 비어 있으면 false.
	 * Seed가 0 이상이면 그 시드로 고정, 음수면 런 서버가 무작위로 정한다.
	 */
	bool StartSoloRun(int32 Seed = -1);

	/** 방장: 파티원 이름(방장이 맨 앞)을 세션에 광고한다. 방 목록의 참가자 칸에 나온다 (AWHLobbyGameMode가 입장/퇴장 때 호출) */
	void UpdateAdvertisedMembers(const TArray<FString>& MemberNames);

	/** 현재 매칭 서브플로우 상태 */
	UFUNCTION(BlueprintPure, Category = "WH|Session")
	EWHSessionStateType GetSessionState() const { return SessionState; }

	/** 친구에게 세션 초대 전송 */
	UFUNCTION(BlueprintCallable, Category = "WH|Session")
	bool SendSessionInviteToFriend(const FString& FriendUniqueNetIdStr);

	/** 로비에서 매치 시작 시 플레이어 슬롯 정보 저장 */
	UFUNCTION(BlueprintCallable, Category = "WH|Lobby")
	void SaveLobbyPlayerData(const FString& UniqueNetId, const FString& PlayerName, int32 InSlotIndex);

	/** 인게임에서 플레이어 이름/슬롯 정보 조회 */
	UFUNCTION(BlueprintCallable, Category = "WH|Lobby")
	bool GetSavedLobbyPlayerData(const FString& UniqueNetId, FString& OutPlayerName, int32& OutSlotIndex) const;

	/** 저장된 로비 플레이어 데이터 초기화 */
	UFUNCTION(BlueprintCallable, Category = "WH|Lobby")
	void ClearSavedLobbyData();

	/** 예상 플레이어 총 인원수 설정 및 조회 (1~3인 협동) */
	UFUNCTION(BlueprintCallable, Category = "WH|Lobby")
	void SetExpectedPlayerCount(int32 Count) { ExpectedPlayerCount = FMath::Clamp(Count, 1, 3); }

	UFUNCTION(BlueprintPure, Category = "WH|Lobby")
	int32 GetExpectedPlayerCount() const { return ExpectedPlayerCount; }

	/** 지금 들어와 있는 세션의 정원 (참가자도 알 수 있음). 세션이 없으면 ExpectedPlayerCount */
	UFUNCTION(BlueprintPure, Category = "WH|Lobby")
	int32 GetCurrentSessionMaxPlayers() const;

	/** 방장이 방 생성 때 입력한 시드. 없으면 -1 (런 서버가 무작위) */
	UFUNCTION(BlueprintPure, Category = "WH|Lobby")
	int32 GetCustomRunSeed() const { return CustomRunSeed; }

	/** 현재 로비가 만석인지 확인 */
	UFUNCTION(BlueprintPure, Category = "WH|Lobby")
	bool IsLobbyFull() const;

	/** 세션 결과 캐싱 (재접속 지원용) */
	UFUNCTION(BlueprintCallable, Category = "WH|Session|Reconnect")
	void CacheSessionResult(const FBlueprintSessionResult& SessionResult);

	/** 캐싱된 유효한 세션이 있는지 여부 */
	UFUNCTION(BlueprintPure, Category = "WH|Session|Reconnect")
	bool HasCachedSession() const { return bHasCachedSession; }

	/** 캐싱된 세션 검색 결과 반환 */
	UFUNCTION(BlueprintPure, Category = "WH|Session|Reconnect")
	FBlueprintSessionResult GetCachedSessionResult() const { return CachedLastSessionResult; }

	/** 캐싱된 직전 세션으로 다이렉트 재접속 시도 */
	UFUNCTION(BlueprintCallable, Category = "WH|Session|Reconnect")
	void RejoinLastSession();

	/** 캐싱된 세션 정보 삭제 */
	UFUNCTION(BlueprintCallable, Category = "WH|Session|Reconnect")
	void ClearCachedSession();

	/** 세션 관련 알림/토스트 메시지 표시 */
	UFUNCTION(BlueprintCallable, Category = "WH|Session|UI")
	void ShowToastNotification(const FText& InMessage, float Duration = 3.0f, APlayerController* PC = nullptr);

	/** 복귀 진입 시 보류 중인 알림이 있다면 표시 */
	UFUNCTION(BlueprintCallable, Category = "WH|Session|UI")
	void CheckAndShowPendingJoinFailure(APlayerController* PC);

	/** 보류 중인 세션 알림이 있는지 확인 */
	UFUNCTION(BlueprintPure, Category = "WH|Session|UI")
	bool HasPendingJoinFailure() const { return !PendingJoinFailureMessage.IsEmpty(); }

	UFUNCTION(BlueprintPure, Category = "WH|Session|UI")
	FText GetPendingJoinFailureMessage() const { return PendingJoinFailureMessage; }

public:
	UPROPERTY(BlueprintAssignable, Category = "WH|Session|Events")
	FOnWHCreateSessionCompleteDelegate OnCreateSessionComplete;

	UPROPERTY(BlueprintAssignable, Category = "WH|Session|Events")
	FOnWHJoinSessionCompleteDelegate OnJoinSessionComplete;

	UPROPERTY(BlueprintAssignable, Category = "WH|Session|Events")
	FOnWHDestroySessionCompleteDelegate OnDestroySessionComplete;

	UPROPERTY(BlueprintAssignable, Category = "WH|Session|Events")
	FOnWHSessionInviteAcceptedDelegate OnSessionInviteAccepted;

	UPROPERTY(BlueprintAssignable, Category = "WH|Session|Events")
	FOnWHSessionTerminatedByHostDelegate OnSessionTerminatedByHost;

	UPROPERTY(BlueprintAssignable, Category = "WH|Session|Events")
	FOnWHJoinFailedDelegate OnJoinFailed;

	UPROPERTY(BlueprintAssignable, Category = "WH|Session|Events")
	FOnWHFindSessionsCompleteDelegate OnFindSessionsComplete;

protected:
	static const FName LobbyLevelName;
	static const FName HubLevelName;
	static const FName MainMenuLevelName;

private:
	UPROPERTY()
	TMap<FString, FWHLobbySavedPlayerDataStruct> SavedLobbyPlayers;

	UPROPERTY()
	int32 ExpectedPlayerCount = 3;

	int32 CustomRunSeed = -1;

	IOnlineSessionPtr SessionInterface;
	TSharedPtr<FOnlineSessionSettings> LastSessionSettings;
	TSharedPtr<FOnlineSessionSearch> LastSessionSearch;
	bool bFindSessionsInProgress = false;

	// OnlineSubsystem Delegate Handles
	FDelegateHandle CreateSessionCompleteDelegateHandle;
	FDelegateHandle JoinSessionCompleteDelegateHandle;
	FDelegateHandle DestroySessionCompleteDelegateHandle;
	FDelegateHandle FindSessionsCompleteDelegateHandle;
	FDelegateHandle SessionUserInviteAcceptedDelegateHandle;
	FDelegateHandle NetworkFailureDelegateHandle;
	FDelegateHandle TravelFailureDelegateHandle;

	enum class EWHPendingReturnDestination : uint8
	{
		None,
		Hub,
		MainMenu
	};

	// Pending Termination Actions
	EWHPendingReturnDestination PendingReturnDestination = EWHPendingReturnDestination::None;
	bool bSessionTerminationNotified = false;

	FText PendingJoinFailureMessage;

	EWHSessionStateType SessionState = EWHSessionStateType::Idle;

	// 기존 세션 파괴 완료 후 이어서 처리할 작업
	bool bCreatingPendingSessionAfterDestroy = false;
	FWHCreateSessionSettingsStruct PendingCreateSettings;
	bool bPendingCreateIsLAN = false;
	bool bPendingRunServerTravel = false;

	/** 이번 출발의 런 서버 URL 목록과 지금 시도 중인 위치 */
	TArray<FString> RunServerURLs;
	int32 RunServerURLIndex = 0;

	void SetSessionState(EWHSessionStateType NewState);
	void BroadcastCreateResult(bool bWasSuccessful);
	void BroadcastFindResult(bool bWasSuccessful, const TArray<FWHLobbySessionEntryStruct>& Entries);
	/** DestroySession이 끝났거나(성공/실패 무관) 파괴할 세션이 없을 때, 보류된 이동을 이어서 실행 */
	void ResumePendingAfterDestroy();
	void PerformTravelToRunServer();

	/** 런 서버가 다른 파티로 바빠서 거절함 → 다음 서버로. 남은 서버가 없으면 false */
	bool TryNextRunServer();

	void PerformReturnToHub();
	void PerformReturnToMainMenu();
	void BroadcastSessionTerminatedToClients(const FString& Reason);
	void HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString);
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString);

	/** 세션 참가 실패 시 공통 처리 */
	void NotifyJoinFailure(const FText& FailMessage, const FString& DebugReason);

	// Pending Join State (이전 세션 정리 후 자동 참가)
	FBlueprintSessionResult PendingSessionToJoin;
	bool bJoiningPendingSessionAfterDestroy = false;
	bool bIsJoiningSession = false;

	// Cached Session for Direct Reconnect
	UPROPERTY()
	FBlueprintSessionResult CachedLastSessionResult;

	UPROPERTY()
	bool bHasCachedSession = false;

	// Internal Callbacks
	void HandleCreateSessionComplete(FName SessionName, bool bWasSuccessful);
	void HandleJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result);
	void HandleDestroySessionComplete(FName SessionName, bool bWasSuccessful);
	void HandleFindSessionsComplete(bool bWasSuccessful);
	void HandleSessionUserInviteAccepted(const bool bWasSuccessful, const int32 ControllerId, FUniqueNetIdPtr UserId, const FOnlineSessionSearchResult& InviteResult);
};
