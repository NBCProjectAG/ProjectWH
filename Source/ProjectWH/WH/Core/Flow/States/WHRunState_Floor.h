#pragma once

#include "CoreMinimal.h"
#include "WH/Core/Flow/WHRunStateBase.h"
#include "WHRunState_Floor.generated.h"

class ADungeonGenerator;
class ADungeonRoomBase;
class UWHDungeonConfigData;
class UWHRoomProgression;
class ULevelSequence;
class ACharacter;
enum class EWHBonfireCutsceneType : uint8;

/**
 * 층 진행 중 (BONFIRE_FLOW.md §2, PCG_DUNGEON_INTEGRATION_v2.md). 진입 시 층 번호/모드를 정한다 (AWHGameState::AdvanceFloor).
 * - 층 전환: (2층부터) 포탈 들어가는 컷신 → 암전 중 맵의 ADungeonGenerator로 이 층 시드/모드 생성 → 시작 방 배치 → 빠져나오는 컷신
 * - 방 사이 이동/문/방 클리어 집계는 UWHRoomProgression
 * - 보스 처치 / 섬멸(모든 방 클리어) → payload.bFloorCleared (토스트)
 * - 생존자가 화톳불 방에 들어오면(NotifyBonfireRoomEntered) = 층 클리어 → Bonfire
 * - 전멸 → RunResult
 * DungeonConfig나 생성기가 없는 맵(L_Hub 테스트)은 층 생성 없이 진행한다.
 */
UCLASS()
class PROJECTWH_API UWHRunState_Floor : public UWHRunStateBase
{
	GENERATED_BODY()

public:
	virtual EWHRunPhaseType GetPhaseType() const override { return EWHRunPhaseType::Floor; }
	virtual void OnEnterState(AWHGameState* InGameState) override;
	virtual void OnExitState() override;
	virtual void GetReplicatedPayload(FWHRunPhasePayloadStruct& OutPayload) const override;

	virtual void OnBossDefeated(AActor* Boss) override;
	virtual void OnStageCleared() override;
	virtual void OnBonfireRoomEntered(APlayerState* Player, AWHBonfire* Bonfire) override;
	virtual void OnFloorReady(APlayerController* Player, AActor* StartRoom) override;
	virtual void OnPlayerDied(APlayerState* Player, APawn* DeadPawn) override;
	virtual void OnPlayerLeft() override;

	/** 층 배치 후 생성된 폰을 예약한 PlayerSpot으로 옮긴다. */
	void PlaceLatePlayer(AController* Player);

	/** 맵에 들어오자마자 시작한 층 생성(1층, 이어 하기)은 층 로딩화면 대신 레벨 로딩화면이 끝까지 덮는다 */
	virtual bool HoldsLoadingScreen() const override { return bPlayersInTransit; }

private:
	void MarkCleared();

	/** 포탈 들어가는 컷신(2층부터) → 끝나면 GenerateFloor */
	void BeginFloorTransition();
	void GenerateFloor();

	UFUNCTION()
	void HandleDungeonGenerated(bool bSuccess);

	/** 접속 중인 전원이 시작 방을 받았으면 FinishFloorTransition */
	void TryFinishFloorTransition();

	/** 전원이 시작 방을 받은 뒤(또는 대기 시간 초과): 시작 방 배치 → 방 진행 시작 → 빠져나오는 컷신 */
	void FinishFloorTransition();

	/** 1층 + 처음 시작한 런: 시작 방에 보급 시체 (시체 상태로 스폰한 몬스터) */
	void SpawnStarterCorpse(ADungeonRoomBase* StartRoom) const;
	/** 매 층: 시작 방 StartFeature 자리에 증강 화톳불 (Config->StartRoomBonfireClass) */
	void SpawnStartBonfire(ADungeonRoomBase* StartRoom) const;
	void MovePlayersToStartRoom(const ADungeonRoomBase* StartRoom);
	bool PlacePlayerAtSpot(ACharacter* Character, const ADungeonRoomBase* StartRoom, int32 Index) const;
	void RefreshPayload();

	/**
	 * 층 전환 중: 화면 암전 유지, 조작 막음, 캐릭터 숨김/정지/충돌 끔.
	 * 충돌을 꺼야 이전 자리에 서 있는 캐릭터가 새로 생기는 방/화톳불 트리거에 걸리지 않는다.
	 */
	void SetPlayersInTransit(bool bInTransit);

	/** 층 전환 시작부터 빠져나오는 컷신까지 이동 입력을 막는다 */
	void SetMoveInputBlocked(bool bBlocked);
	void PlayCutsceneForAll(EWHBonfireCutsceneType Type, const TSoftObjectPtr<ULevelSequence>& Sequence, const FTransform& Origin) const;

	bool bFloorCleared = false;

	UPROPERTY(Transient)
	TWeakObjectPtr<ADungeonGenerator> Generator;

	UPROPERTY(Transient)
	TObjectPtr<const UWHDungeonConfigData> Config;

	UPROPERTY(Transient)
	TObjectPtr<UWHRoomProgression> Progression;

	FTimerHandle TransitionTimerHandle;
	bool bPlayersInTransit = false;

	/** 새 층 시작 방 도착을 기다리는 중 / 도착을 알린 플레이어 */
	bool bAwaitingFloorReady = false;
	TSet<TWeakObjectPtr<APlayerController>> FloorReadyPlayers;
	TMap<TWeakObjectPtr<APlayerState>, int32> PendingStartRoomPlayers;
	bool bMoveInputBlocked = false;
};
