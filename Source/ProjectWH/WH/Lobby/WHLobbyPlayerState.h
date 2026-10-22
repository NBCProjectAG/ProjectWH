#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "UObject/PrimaryAssetId.h"
#include "WHLobbyPlayerState.generated.h"

/**
 * L_Lobby(리슨서버) 전용 PlayerState. 레디 여부만 복제한다 — 팀/슬롯 없음 (GAME_FLOW.md §3).
 * 런 PlayerState(AWHPlayerState)와 분리해서 런 전용 데이터가 로비에 섞이지 않게 한다.
 */
UCLASS()
class PROJECTWH_API AWHLobbyPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "WH|Lobby")
	bool IsReady() const { return bReady; }

	/** 서버 전용. AWHLobbyPlayerController::Server_SetReady에서 호출. */
	void SetReady(bool bInReady);

	/** 방장 (리슨서버 주인). 방장은 준비 대신 "등반 시작"을 누른다 */
	UFUNCTION(BlueprintPure, Category = "WH|Lobby")
	bool IsHost() const { return bHost; }

	/** 서버 전용. AWHLobbyGameMode::PostLogin */
	void SetHost() { bHost = true; }

	/** 서버 전용. 접속 옵션 ?Hero=를 AWHLobbyGameMode::InitNewPlayer가 걸러서 넣는다. 런 서버 이동 때 파티 영웅 목록(?PartyHeroes=)이 된다. */
	FPrimaryAssetId GetHeroId() const { return HeroId; }
	void SetHeroId(const FPrimaryAssetId& InHeroId) { HeroId = InHeroId; }

	/** 현재 월드 GameState의 PlayerArray 기준 레디 인원/전체 인원 (서버·클라 공용) */
	static void CountReadyPlayers(const UObject* WorldContextObject, int32& OutReadyCount, int32& OutTotalCount);

private:
	UFUNCTION()
	void OnRep_Ready();

	/** Message.Lobby.ReadyChanged 발행 (서버는 SetReady, 클라는 OnRep에서) */
	void BroadcastReadyChanged();

	UPROPERTY(ReplicatedUsing = OnRep_Ready)
	bool bReady = false;

	UPROPERTY(Replicated)
	bool bHost = false;

	FPrimaryAssetId HeroId;
};
