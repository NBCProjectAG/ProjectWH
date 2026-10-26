#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "WH/Core/Flow/WHRunPhaseTypes.h"
#include "WHRecordTypes.h"
#include "WHRunRecordComponent.generated.h"

class APlayerState;
class UWHRunSaveGame;
struct FWHRoomMessageStruct;
struct FWHRoomEnteredMessageStruct;

/**
 * UWHRunRecordComponent — 서버에서 한 판 기록을 모은다 (AWHGameState에 붙음, RECORDS.md §4).
 *  - 다른 담당 액터가 보내는 Message.Stat.Report, 방 클리어/입장(돌파한 방)을 받아 PlayerState 통계에 넣는다.
 *  - 층마다 미니맵을 찍어 두고, 판이 끝나면(RunResult) 결과 패킷을 각 클라에 보낸다.
 * 캐릭터/아이템/상인 등 코어 코드는 PlayerState::AddStat을 직접 부른다.
 */
UCLASS(ClassGroup = (WH))
class PROJECTWH_API UWHRunRecordComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHRunRecordComponent();

	/** 서버: 새 층 시작 (AWHGameState::AdvanceFloor). 전원 층 수 +1, 첫 층이면 판 시작 시각 */
	void HandleFloorAdvanced();

	/** 서버: 화톳불 방을 떠나 다음 층/결과로 (돌파한 방 +1) */
	void HandleBonfireDeparted();

	/** 서버: 지금 월드에 있는 층의 방들을 Floor 층 미니맵으로 저장 (층을 지우기 전 / 판 종료 시). 이미 찍은 층이면 무시 */
	void CaptureFloorMap(int32 Floor);

	/** 서버: 판 종료 → 결과 패킷을 각 클라에 */
	void FinishRun(EWHRunOutcomeType Outcome);

	/** 서버: 솔로 중단 저장에 지나온 층 미니맵을 담는다 (탐험 시간은 갱신해서 플레이어 통계에) */
	void SaveRunState(UWHRunSaveGame& SaveGame) const;

	/** 서버: 이어 하기. 탐험 시간을 이어 세고, 저장된 층은 이미 센 층이라 다음 층 진입 한 번은 층 수를 더하지 않는다 */
	void LoadRunState(const UWHRunSaveGame& SaveGame);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleStatReport(FGameplayTag Channel, const FWHStatReportMessageStruct& Message);
	void HandleRoomCleared(FGameplayTag Channel, const FWHRoomMessageStruct& Message);
	void HandleRoomEntered(FGameplayTag Channel, const FWHRoomEnteredMessageStruct& Message);

	bool IsOpenPassageFloor() const;
	void UpdatePlaySeconds() const;

	FGameplayMessageListenerHandle StatReportHandle;
	FGameplayMessageListenerHandle RoomClearedHandle;
	FGameplayMessageListenerHandle RoomEnteredHandle;

	/** 뚫린 통로 층: 플레이어별 지금 있는 방 / 이미 돌파로 센 방 (층이 바뀌면 비운다) */
	TMap<TWeakObjectPtr<APlayerState>, TWeakObjectPtr<AActor>> CurrentRooms;
	TMap<TWeakObjectPtr<APlayerState>, TSet<TWeakObjectPtr<AActor>>> CountedRooms;

	TArray<FWHFloorMapStruct> FloorMaps;

	/** 층 번호 → 그 층 모드 에셋 이름 (미니맵은 다음 층이 시작된 뒤에 찍으므로 미리 적어 둔다) */
	TMap<int32, FName> FloorModes;

	/** 첫 층 시작 서버 시각 (음수 = 아직 시작 전) */
	double RunStartSeconds = -1.0;
	int32 StartPartySize = 0;
	bool bRunFinished = false;

	/** 이어 하기로 저장된 층을 다시 여는 중 (그 층 진입은 이미 셌다) */
	bool bResumingFloor = false;
};
