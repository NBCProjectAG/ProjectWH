#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/DataTable.h"
#include "Generation/Struct/DungeonLayoutStruct.h"
#include "WHDungeonConfigData.generated.h"

class AWHMonsterCharacterBase;
class ADungeonRoomBase;
class ADungeonDoor;
class ADungeonClosingWall;
class ULevelSequence;
class UWHFloorModeData;

/** One selectable floor mode. Room/connector classes here override the mode and chapter defaults. */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHFloorModeEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mode")
	TObjectPtr<UWHFloorModeData> FloorMode = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<ADungeonRoomBase> StartRoomClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<ADungeonRoomBase> BonfireRoomClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connectors")
	TSubclassOf<ADungeonDoor> DoorClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connectors")
	TSubclassOf<AActor> PassageClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connectors")
	TSubclassOf<ADungeonClosingWall> ClosingWallClass;
};

/** One chapter, configured inline in DA_WHDungeonConfig. */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHChapterConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chapter")
	FText ChapterName;

	/** Optional defaults for every floor-mode entry in this chapter. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<ADungeonRoomBase> StartRoomClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<ADungeonRoomBase> BonfireRoomClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connectors")
	TSubclassOf<ADungeonDoor> DoorClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connectors")
	TSubclassOf<AActor> PassageClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connectors")
	TSubclassOf<ADungeonClosingWall> ClosingWallClass;

	/** 이 장의 조명 환경 (스카이라이트·노출 BP). 층을 만들 때 서버가 스폰하고, 장이 바뀌면 교체한다 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lighting")
	TSubclassOf<AActor> LightingEnvironmentClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Modes")
	TArray<FWHFloorModeEntry> NormalFloorRooms;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Modes")
	TArray<FWHFloorModeEntry> ChapterFinalFloorRooms;
};

/**
 * 장 목록과 공통 던전 설정. BP_WHGameMode의 DungeonConfig에 지정.
 * 에셋: /Game/WH/PCG/Data/DA_WHDungeonConfig  (PCG_DUNGEON_INTEGRATION_v2.md §8)
 */
UCLASS(BlueprintType)
class PROJECTWH_API UWHDungeonConfigData : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Chapter index is zero-based; floor 1 uses Chapters[0]. Null means legacy mode lists or an invalid floor. */
	const FWHChapterConfig* GetChapterForFloor(int32 Floor, int32 FloorsPerChapter) const;
	const FWHFloorModeEntry* GetEntryForFloor(int32 Floor, int32 FloorsPerChapter, int32 EntryIndex) const;
	TArray<TObjectPtr<UWHFloorModeData>> GetModeCandidatesForFloor(int32 Floor, int32 FloorsPerChapter) const;

	/** 이 층 모드로 생성기에 넘길 구성: 시작 방 → 모드 방들 → 모드 앞 방들 → 화톳불 방 */
	FDungeonLayoutStruct MakeLayout(const UWHFloorModeData* Mode, const FWHChapterConfig* Chapter,
		const FWHFloorModeEntry* Entry) const;

	/** Entries are in chapter order. Adding one extends the run by FloorsPerChapter floors. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Chapters")
	TArray<FWHChapterConfig> Chapters;

	// ── 공통 방 (기존 설정 에셋과의 호환용 기본값) ──

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<ADungeonRoomBase> StartRoomClass;

	/** 모든 층의 마지막 방 기본값. 모드/장에 값이 있으면 그 값을 사용한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<ADungeonRoomBase> BonfireRoomClass;

	/** LockedRooms 모드의 방 연결부 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<ADungeonDoor> DoorClass;

	/** OpenPassages 모드의 방 연결부 (비우면 그냥 뚫린 구멍) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<AActor> PassageClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<ADungeonClosingWall> ClosingWallClass;

	// ── 장 목록이 비어 있을 때만 사용하는 기존 층 모드 후보 ──

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Modes")
	TArray<TObjectPtr<UWHFloorModeData>> NormalFloorModes;

	/** 장의 마지막 층 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Modes")
	TArray<TObjectPtr<UWHFloorModeData>> ChapterFinalFloorModes;

	// ── 시작 방 ──

	/** 1층 시작 방 (UWHRoomSpotComponent StartFeature 자리) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "StartRoom")
	TSubclassOf<AActor> ElementSelectBonfireClass;

	/** 2층부터 시작 방에 확률로 등장. 일반 방 비밀상인과 별개 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "StartRoom")
	TSubclassOf<AActor> StartRoomMerchantClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "StartRoom", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float StartRoomMerchantChance = 0.2f;

	/** 1층 시작 방 보급 시체 (UWHRoomSpotComponent StarterCorpse 자리). 처음 시작한 런에만, 이어 하기엔 없음 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "StartRoom")
	TSubclassOf<AWHMonsterCharacterBase> StarterCorpseClass;

	/** 보급 시체가 주는 보상 (몬스터 기본 드롭 대신) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "StartRoom", meta = (RowType = "WHLootTableRowStruct"))
	FDataTableRowHandle StarterCorpseLootProfile;

	// ── 방 이동 ──

	/** 클리어한 방에서 안 간 방 문 앞에 서면 도는 카운트다운. 살아 있는 전원이 모이면 바로 이동 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Progression", meta = (ClampMin = "0.0"))
	float RoomAdvanceCountdownSeconds = 20.0f;

	/** 방 이동 순간이동 전후 화면 암전 시간 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Progression", meta = (ClampMin = "0.0"))
	float RoomTransitionFadeSeconds = 0.3f;

	// ── 층 전환 컷신 ──

	/** 화톳불 방 포탈로 들어가는 컷신 (AWHBonfirePortal 기준). 끝나면 다음 층 생성 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cutscene")
	TSoftObjectPtr<ULevelSequence> PortalEnterSequence;

	/** 시작 방에서 빠져나오는 컷신 (시작 방 PortalExit 자리 기준). 1층 포함 매 층 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Cutscene")
	TSoftObjectPtr<ULevelSequence> PortalExitSequence;
};
