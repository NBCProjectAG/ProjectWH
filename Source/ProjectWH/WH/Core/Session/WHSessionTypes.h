#pragma once

#include "CoreMinimal.h"
#include "FindSessionsCallbackProxy.h"
#include "GameFramework/PlayerState.h"
#include "WHSessionTypes.generated.h"

/**
 * @brief 매칭 서브플로우 상태 (GAME_FLOW.md §3 "EWHSessionState").
 *        Idle/CreatingMatch/FindingMatch/JoiningMatch는 L_Hub 위의 UI 단계, InMatch부터는 L_Lobby.
 */
UENUM(BlueprintType)
enum class EWHSessionStateType : uint8
{
	Idle,
	CreatingMatch,
	FindingMatch,
	JoiningMatch,
	InMatch,
	AllReady
};

/** GMR payload: Message.Session.StateChanged */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHSessionStateChangedMessageStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Session")
	EWHSessionStateType NewState = EWHSessionStateType::Idle;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Session")
	EWHSessionStateType PreviousState = EWHSessionStateType::Idle;
};

/** GMR payload: Message.Session.CreateCompleted / JoinCompleted / Terminated / ToastRequested */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHSessionResultMessageStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Session")
	bool bSuccess = false;

	/** 실패/종료 사유 또는 토스트 문구. 성공 시 비어 있음. */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Session")
	FText Message;
};

/**
 * @brief 방 생성 시 방장이 지정하는 설정값
 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHCreateSessionSettingsStruct
{
	GENERATED_BODY()

	FWHCreateSessionSettingsStruct()
		: RoomName(TEXT(""))
		, bFriendsOnly(false)
		, PlayerCount(3)
	{
	}

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WH|Session")
	FString RoomName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WH|Session")
	bool bFriendsOnly = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WH|Session", meta = (ClampMin = "1", ClampMax = "3"))
	int32 PlayerCount = 3;

	/** 방장이 시드를 직접 입력했는가. 직접 입력한 판은 업적/통계/도감 기록 제외 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WH|Session")
	bool bUseCustomSeed = false;

	/** 직접 입력한 시드 (0 이상). bUseCustomSeed가 false면 무시하고 런 서버가 무작위로 정한다 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WH|Session", meta = (ClampMin = "0", EditCondition = "bUseCustomSeed"))
	int32 CustomSeed = 0;
};

/**
 * @brief 로비 방 목록 조회 시 표시할 세션 정보 구조체
 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHLobbySessionEntryStruct
{
	GENERATED_BODY()

	FWHLobbySessionEntryStruct()
		: RoomName(TEXT(""))
		, CurrentPlayers(0)
		, MaxPlayers(3)
		, MapName(TEXT(""))
	{
	}

	/** @brief 방 이름 (다국어 지원) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Session")
	FString RoomName;

	/** @brief 현재 참가 인원수 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Session")
	int32 CurrentPlayers = 0;

	/** @brief 최대 방 정원 (1~3인) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Session")
	int32 MaxPlayers = 3;

	/** @brief 표시용 맵 이름 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Session")
	FString MapName;

	/** 파티원 이름 (방장이 맨 앞). 방장이 로비에서 갱신해 광고한다 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Session")
	TArray<FString> MemberNames;

	/** 방장이 시드를 직접 입력한 판 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Session")
	bool bCustomSeed = false;

	/** 방장이 입력한 시드 (bCustomSeed일 때만 뜻이 있다) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Session")
	int32 SeedValue = 0;

	/** @brief 방 입장 시 JoinSession에 전달할 세션 데이터 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Session")
	FBlueprintSessionResult SessionResult;
};

/** GMR payload: Message.Session.FindCompleted */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHSessionFindCompletedMessageStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Session")
	bool bSuccess = false;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Session")
	TArray<FWHLobbySessionEntryStruct> Results;
};

/** GMR payload: Message.Lobby.ReadyChanged / Message.Lobby.AllReady */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHLobbyReadyChangedMessageStruct
{
	GENERATED_BODY()

	/** 레디를 바꾼 플레이어. AllReady에서는 null. */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Lobby")
	TObjectPtr<APlayerState> PlayerState = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Lobby")
	bool bReady = false;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Lobby")
	int32 ReadyCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Lobby")
	int32 TotalCount = 0;
};

/** GMR payload: Message.Lobby.MembersChanged (각 머신 로컬) — 파티원이 들어오거나 나가거나, 방장·이름·영웅이 바뀜 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHLobbyMembersChangedMessageStruct
{
	GENERATED_BODY()

	/** 바뀐 파티원. 나가는 중이면 이미 GameState 목록에서 빠져 있다 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Lobby")
	TObjectPtr<APlayerState> PlayerState = nullptr;
};

/** GMR payload: Message.Party.BoardOpened (클라 로컬) — 허브 파티 보드를 열었음. 신호만 있고 실을 값은 없다 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHPartyBoardOpenedMessageStruct
{
	GENERATED_BODY()
};

/**
 * @brief 로비에서 인게임으로 전환 시 플레이어의 슬롯 정보를 보존하기 위한 데이터 구조체 (PvP 팀 요소 제거, 협동 3인용)
 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHLobbySavedPlayerDataStruct
{
	GENERATED_BODY()

	FWHLobbySavedPlayerDataStruct()
		: UniqueNetId(TEXT(""))
		, PlayerName(TEXT(""))
		, SlotIndex(INDEX_NONE)
	{
	}

	FWHLobbySavedPlayerDataStruct(const FString& InUniqueNetId, const FString& InPlayerName, int32 InSlotIndex)
		: UniqueNetId(InUniqueNetId)
		, PlayerName(InPlayerName)
		, SlotIndex(InSlotIndex)
	{
	}

	/** @brief 플레이어 고유 Net ID (스팀 CSteamID 등) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WH|Session")
	FString UniqueNetId;

	/** @brief 플레이어 표시 닉네임 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WH|Session")
	FString PlayerName;

	/** @brief 플레이어가 점유 중인 슬롯 인덱스 (0~2) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WH|Session")
	int32 SlotIndex = INDEX_NONE;
};
