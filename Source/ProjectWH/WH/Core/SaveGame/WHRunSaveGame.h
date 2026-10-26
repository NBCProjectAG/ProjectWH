#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "UObject/PrimaryAssetId.h"
#include "GridInventoryTypes.h"
#include "WH/Item/Types/WHItemStatTypes.h"
#include "WH/Item/Components/WHRelicComponent.h"
#include "WH/Record/WHRecordTypes.h"
#include "WHRunSaveGame.generated.h"

/** 어느 체크포인트에서 저장했는지. 이어 하면 이 지점부터 다시 시작한다 */
UENUM()
enum class EWHRunCheckpointType : uint8
{
	/** 층 시작 방에 도착한 직후. 같은 시드로 그 층을 다시 생성해 시작 방부터 */
	FloorStart,

	/** 화톳불 방에 들어와 사망자 부활까지 끝난 직후 (휴식·증강 선택 전). 같은 층을 다시 생성해 화톳불 방부터 */
	Bonfire
};

/** 솔로 플레이어 한 명의 런 상태. 쿨타임·지속 효과·전투 상태는 저장하지 않는다 */
USTRUCT()
struct PROJECTWH_API FWHRunSavePlayerStruct
{
	GENERATED_BODY()

	UPROPERTY()
	FPrimaryAssetId HeroId;

	/** 1층 첫 방에서 고른 원소 (안 골랐으면 None) */
	UPROPERTY()
	FName StartingElement;

	/** 적용 순서대로의 증강 노드. 불러올 때 이 순서로 다시 적용한다 */
	UPROPERTY()
	TArray<FName> PickedAugments;

	UPROPERTY()
	int32 Gold = 0;

	/** 현재 값만. 최대값은 영웅 + 아이템 + 증강에서 다시 계산된다 */
	UPROPERTY()
	float Health = 0.f;

	UPROPERTY()
	float Mana = 0.f;

	UPROPERTY()
	TArray<FGridInventorySavedSlot> InventorySlots;

	/** 장비 랜덤 능력치 (InventorySlots의 InstanceId 기준) */
	UPROPERTY()
	TArray<FWHItemInstanceStatsStruct> ItemStats;

	UPROPERTY()
	TArray<FWHRelicEntry> Relics;

	UPROPERTY()
	bool bBonusRelicSlotUnlocked = false;

	/** 퀵슬롯 칸별 아이템 (빈 칸 = None) */
	UPROPERTY()
	TArray<FName> QuickSlotItemIds;

	/** 한 판 기록 (통계, 획득 아이템, 고른 증강, 처치, 사망 원인). 이어 하면 이어서 세고, 포기하면 이걸로 "이탈" 판을 남긴다 */
	UPROPERTY()
	FWHPlayerRunResultStruct Record;
};

/**
 * UWHRunSaveGame — 솔로 런 중단 저장 (슬롯 WHRunSuspend). 읽고 쓰는 건 UWHRunSaveSubsystem만.
 * 체크포인트에서만 저장하고, 런이 끝나면(클리어/전멸/포기) 지운다.
 */
UCLASS()
class PROJECTWH_API UWHRunSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	/** 아이템·증강 ID가 바뀌는 패치 등으로 형식이 바뀌면 올린다. 다른 버전의 저장은 이어 할 수 없음으로 지운다 */
	static constexpr int32 CurrentVersion = 1;

	UPROPERTY()
	int32 SaveVersion = CurrentVersion;

	/** 저장한 런 맵 (긴 패키지 이름) */
	UPROPERTY()
	FString RunMap;

	UPROPERTY()
	EWHRunCheckpointType Checkpoint = EWHRunCheckpointType::FloorStart;

	UPROPERTY()
	int32 RunSeed = 0;

	UPROPERTY()
	bool bCustomSeed = false;

	/** 체크포인트의 층 (1부터) */
	UPROPERTY()
	int32 Floor = 0;

	/** 그 층을 생성하기 직전의 콘텐츠 순번 (상자/상인 내용이 같게 나오도록) */
	UPROPERTY()
	TMap<FName, int32> ContentIndices;

	/** 지나온 층 미니맵 (결과 화면/시드 이력) */
	UPROPERTY()
	TArray<FWHFloorMapStruct> FloorMaps;

	UPROPERTY()
	FWHRunSavePlayerStruct Player;
};
