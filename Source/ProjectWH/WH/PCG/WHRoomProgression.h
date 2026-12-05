#pragma once

#include "CoreMinimal.h"
#include "TimerManager.h"
#include "UObject/Object.h"
#include "Generation/Struct/DungeonConnectionStruct.h"
#include "WHRoomProgression.generated.h"

class ADungeonGenerator;
class ADungeonRoomBase;
class AWHCharacter;
class UWHRoomComponent;
class UWHFloorModeData;
class UWHDungeonConfigData;
class AWHTreasureChest;

/**
 * 한 층 동안 방 사이 이동을 맡는다 (서버, UWHRunState_Floor가 층마다 만든다). PCG_DUNGEON_INTEGRATION_v2.md §5
 * - 포탈: 현재 방이 클리어되면 아직 방문하지 않은 방으로 이어지는 포탈만 열린다.
 * - 포탈 앞에 살아 있는 사람이 서면 카운트다운. 전원이 모이거나 시간이 끝나면
 *   암전 → 살아 있는 전원을 다음 방 입구 안쪽으로 순간이동 → 밝아지면 방 시작. 문 앞이 비면 취소.
 */
UCLASS()
class PROJECTWH_API UWHRoomProgression : public UObject
{
	GENERATED_BODY()

public:
	void Start(ADungeonGenerator* Generator, const UWHFloorModeData* Mode, const UWHDungeonConfigData* Config);
	void Stop();

	/** 플레이어를 가운데 기준 좌우로 번갈아 세울 때 Index번째의 옆 거리 (0, +1, -1, +2 ... 칸). 층 시작 배치도 같이 쓴다 */
	static float GetSideOffset(int32 Index);

	/** 방 이동 카운트다운이 끝나는 서버 시각. 없으면 -1 (payload로 HUD에 표시) */
	float GetAdvanceEndTimeSeconds() const { return AdvanceEndTimeSeconds; }

	/** 카운트다운이 시작/취소될 때 */
	FSimpleMulticastDelegate OnAdvanceCountdownChanged;

	/**
	 * 이어 하기(화톳불 체크포인트): 살아 있는 전원을 화톳불 방 입구 안쪽에 세우고 그 방을 시작한다.
	 * 시작과 함께 Bonfire로 전이하므로 부른 쪽(Floor 상태)은 그 뒤에 아무것도 하지 말 것. 화톳불 방이 없으면 false.
	 */
	bool StartAtBonfireRoom();

private:
	/** 층 지도(AWHGameState의 UWHFloorMapComponent)에 이번 층 그래프를 넣는다 */
	void BuildFloorMap(const ADungeonGenerator* Generator, const UWHFloorModeData* Mode) const;
	/** 지도에서 미지로 가린 방으로 가는 포탈을 UnknownRoomPortalClass로 바꾼다 (비어 있으면 그대로) */
	void ReplaceUnknownRoomPortals(ADungeonGenerator* Generator, const UWHFloorModeData* Mode);

	void HandleRoomStateChanged(UWHRoomComponent* Room);

	/** 방 전투 시작 → 전투(보스방이면 보스) 곡. 클리어는 HandleRoomStateChanged에서 평상시로 */
	void HandleRoomCombatStarted(UWHRoomComponent* Room);

	/** 화톳불 방이 시작됨 = 층 클리어 (AWHGameMode::NotifyBonfireRoomEntered) */
	void NotifyBonfireRoomReached(const UWHRoomComponent* Room) const;
	/** 일반 방을 처치로 클리어하면 확률로 마지막에 쓰러진 몬스터 자리에 보상 상자 */
	void TrySpawnRoomClearChest(UWHRoomComponent* Room) const;
	void RefreshPortals();

	/** 이 연결로 다음 방에 갈 수 있으면 갈 방을 돌려준다 */
	UWHRoomComponent* GetAdvanceTarget(const FDungeonConnectionStruct& Connection) const;

	void TickCountdown();
	void SetCountdown(int32 ConnectionIndex);
	int32 CountPlayersAtPortal(const class ADungeonPortal* Portal, const TArray<AWHCharacter*>& Living) const;

	void BeginAdvance(int32 ConnectionIndex);
	/** 연결 입구에서 Target 방 안쪽으로 들어가 좌우로 나란히 세운다 */
	void PlaceInsideRoom(const FDungeonConnectionStruct& Connection, const UWHRoomComponent* Target, const TArray<AWHCharacter*>& Characters) const;
	void TeleportIntoTarget();
	void BeginArrivalFadeIn();
	void FinishAdvance();
	void ReleaseAdvancingPlayers(bool bClearFade);

	TArray<AWHCharacter*> GetLivingCharacters() const;
	float GetServerTime() const;

	UPROPERTY(Transient)
	TArray<FDungeonConnectionStruct> Connections;

	TArray<TWeakObjectPtr<UWHRoomComponent>> Rooms;
	TArray<TWeakObjectPtr<ADungeonRoomBase>> NodeRooms;
	TWeakObjectPtr<AActor> CurrentRoom;

	float CountdownSeconds = 20.0f;
	float FadeSeconds = 0.3f;
	float ArrivalHoldSeconds = 0.25f;

	float RoomClearChestChance = 0.f;

	UPROPERTY(Transient)
	TSubclassOf<AWHTreasureChest> RoomClearChestClass;

	int32 CountdownConnection = INDEX_NONE;
	float AdvanceEndTimeSeconds = -1.0f;
	FTimerHandle CountdownTimerHandle;

	int32 AdvancingConnection = INDEX_NONE;
	TWeakObjectPtr<UWHRoomComponent> AdvanceTarget;
	TArray<TWeakObjectPtr<AWHCharacter>> AdvancingCharacters;
	FTimerHandle AdvanceTimerHandle;
};
