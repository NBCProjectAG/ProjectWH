#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "WHLobbyGameMode.generated.h"

/**
 * L_Lobby(방장 리슨서버) 경량 GameMode. 팀/슬롯 없이 파티원 레디만 관리하고,
 * 전원 레디 시 고정 데디서버 주소로 전원을 ClientTravel 시킨다 (GAME_FLOW.md §3).
 * 맵 WorldSettings가 아니라 UWHSessionSubsystem의 ServerTravel URL(?game=)로 지정된다.
 */
UCLASS(Config = Game)
class PROJECTWH_API AWHLobbyGameMode : public AGameMode
{
	GENERATED_BODY()

public:
	AWHLobbyGameMode();

	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;

	/** 누군가 레디를 바꿨을 때 (AWHLobbyPlayerController::Server_SetReady) — 전원 레디면 출발 */
	void HandleReadyChanged();

protected:
	/** 고정 데디서버 주소 (IP:Port). DefaultGame.ini [/Script/ProjectWH.WHLobbyGameMode] RunServerAddress= */
	UPROPERTY(Config, EditDefaultsOnly, Category = "WH|Lobby")
	FString RunServerAddress = TEXT("127.0.0.1:7777");

	/** 원격 클라이언트에 이동 RPC가 전달될 시간을 벌기 위해 호스트는 이만큼 늦게 떠난다 (호스트가 떠나면 리슨서버가 닫힘) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Lobby")
	float HostTravelDelaySeconds = 1.0f;

private:
	void StartRunTravel();

	bool bRunTravelStarted = false;
	FTimerHandle HostTravelTimerHandle;
};
