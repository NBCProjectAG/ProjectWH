#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "WHLobbyGameMode.generated.h"

/**
 * L_Lobby(방장 리슨서버) 경량 GameMode. 팀/슬롯 없이 파티원 레디만 관리하고,
 * 전원 레디 시 런 데디서버로 전원을 ClientTravel 시킨다 (GAME_FLOW.md §3).
 * 맵 WorldSettings가 아니라 UWHSessionSubsystem의 ServerTravel URL(?game=)로 지정된다.
 */
UCLASS(Config = Game)
class PROJECTWH_API AWHLobbyGameMode : public AGameMode
{
	GENERATED_BODY()

public:
	AWHLobbyGameMode();

	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;

	/** 각자 고른 영웅(?Hero=, UWHLocalPlayer가 붙임)을 기억해 둔다 — 런 서버 URL의 ?PartyHeroes= */
	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal = TEXT("")) override;

	/** 입장/퇴장 때 파티원 이름을 세션에 광고 (방 목록의 참가자 칸) */
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;

	/** 방장이 "등반 시작" (AWHLobbyPlayerController::Server_StartRun) — 전원 준비됐으면 출발 */
	void RequestStartRun(APlayerController* Requester);

	/** 혼자 출발할 때 여는 맵 (허브에서 바로 솔로 런을 시작할 때도 이 설정을 쓴다) */
	const TSoftObjectPtr<UWorld>& GetSoloRunMap() const { return SoloRunMap; }

protected:
	/**
	 * 런 데디서버 주소 목록 (IP:Port). DefaultGame.ini [/Script/ProjectWH.WHLobbyGameMode] +RunServerAddresses=
	 * 앞에서부터 시도하고, 다른 파티가 쓰고 있는 서버는 건너뛴다.
	 */
	UPROPERTY(Config, EditDefaultsOnly, Category = "WH|Lobby")
	TArray<FString> RunServerAddresses;

	/** 혼자 출발하면 런 서버 대신 이 맵을 이 머신에서 연다 (솔로 런, ?Solo). DefaultGame.ini SoloRunMap= */
	UPROPERTY(Config, EditDefaultsOnly, Category = "WH|Lobby")
	TSoftObjectPtr<UWorld> SoloRunMap;

	/** 원격 클라이언트에 이동 RPC가 전달될 시간을 벌기 위해 호스트는 이만큼 늦게 떠난다 (호스트가 떠나면 리슨서버가 닫힘) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Lobby")
	float HostTravelDelaySeconds = 1.0f;

private:
	void StartRunTravel();

	/** 방장이 맨 앞(입장 순서). Exiting은 뺀다 */
	void AdvertiseMembers(const AController* Exiting = nullptr);

	bool bRunTravelStarted = false;
	FTimerHandle HostTravelTimerHandle;
};
