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
class UWHMusicSetData;

/** One selectable floor mode. Room/connector classes here override the mode and region defaults. */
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
	TSubclassOf<ADungeonClosingWall> ClosingWallClass;
};

/** 지역 하나 (고블린 동굴, 언데드 마을 ...). 지역은 2층: 첫 층과 마지막 층. DA_WHDungeonConfig에 순서대로 둔다 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHRegionConfig
{
	GENERATED_BODY()

	/** 층 로딩화면의 지역 이름 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Region")
	FText RegionName;

	/** 지역 첫 층의 층 로딩화면 하단 문구. 비워 두면 안 보인다 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Region")
	FText FirstFloorLore;

	/** 지역 마지막 층(보스층)의 층 로딩화면 하단 문구. 비워 두면 안 보인다 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Region")
	FText FinalFloorLore;

	/** Optional defaults for every floor-mode entry in this region. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<ADungeonRoomBase> StartRoomClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<ADungeonRoomBase> BonfireRoomClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connectors")
	TSubclassOf<ADungeonDoor> DoorClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Connectors")
	TSubclassOf<ADungeonClosingWall> ClosingWallClass;

	/** 이 지역의 조명 환경 (스카이라이트·노출 BP). 층을 만들 때 서버가 스폰하고, 지역이 바뀌면 교체한다 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lighting")
	TSubclassOf<AActor> LightingEnvironmentClass;

	/** 이 지역의 BGM (평상시·전투·보스). 층을 만들 때 서버가 GameState로 복제한다. 비우면 맵 곡 (WH Audio) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	TObjectPtr<UWHMusicSetData> Music;

	/** 지역 첫 층의 층 모드 후보 (시드로 하나) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Modes")
	TArray<FWHFloorModeEntry> RegionFirstFloor;

	/** 지역 마지막 층(보스층)의 층 모드 후보 (시드로 하나) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Modes")
	TArray<FWHFloorModeEntry> RegionFinalFloor;
};

/**
 * 지역 목록과 공통 던전 설정. 런에 쓰는 에셋은 프로젝트 설정 > WH Dungeon (UWHDungeonSettings).
 * 에셋: /Game/WH/PCG/Data/DA_WHDungeonConfig  (PCG_DUNGEON_INTEGRATION_v2.md §8)
 */
UCLASS(BlueprintType)
class PROJECTWH_API UWHDungeonConfigData : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 지역 하나의 층 수 (첫 층 + 마지막 층) */
	static constexpr int32 FloorsPerRegion = 2;

	/** 1층 = Regions[0]. 목록을 넘어선 층이면 nullptr */
	const FWHRegionConfig* GetRegionForFloor(int32 Floor) const;
	const FWHFloorModeEntry* GetEntryForFloor(int32 Floor, int32 EntryIndex) const;
	TArray<TObjectPtr<UWHFloorModeData>> GetModeCandidatesForFloor(int32 Floor) const;
	/** 그 층의 로딩화면 문구 (지역 첫 층 / 마지막 층). 목록을 넘어선 층이면 빈 문구 */
	FText GetFloorLore(int32 Floor) const;
	int32 GetTotalFloors() const { return Regions.Num() * FloorsPerRegion; }

	/** 첫 지역 이름·문구를 에셋 레지스트리 태그로 남긴다 — 클라가 에셋(방 BP까지 수백 개)을 올리지 않고 런 시작 카드에 쓴다 */
	static const FName FirstRegionNameTag;
	static const FName FirstRegionLoreTag;
	virtual void GetAssetRegistryTags(FAssetRegistryTagsContext Context) const override;

	/** 이 층 모드로 생성기에 넘길 구성: 시작 방 → 모드 방들 → 모드 앞 방들 → 화톳불 방 */
	FDungeonLayoutStruct MakeLayout(const UWHFloorModeData* Mode, const FWHRegionConfig* Region,
		const FWHFloorModeEntry* Entry) const;

	/** 위에서부터 순서대로. 지역 하나가 FloorsPerRegion 층 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Regions")
	TArray<FWHRegionConfig> Regions;

	// ── 공통 방 (기존 설정 에셋과의 호환용 기본값) ──

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<ADungeonRoomBase> StartRoomClass;

	/** 모든 층의 마지막 방 기본값. 모드/지역에 값이 있으면 그 값을 사용한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<ADungeonRoomBase> BonfireRoomClass;

	/** 방 연결부 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<ADungeonDoor> DoorClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<ADungeonClosingWall> ClosingWallClass;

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
