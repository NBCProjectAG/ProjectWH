#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Generation/Struct/DungeonLayoutStruct.h"
#include "WHDungeonConfigData.generated.h"

class ADungeonRoomBase;
class ADungeonDoor;
class ADungeonClosingWall;
class ULevelSequence;
class UWHFloorModeData;

/**
 * 모든 층 공통 던전 설정. BP_WHGameMode의 DungeonConfig에 지정.
 * 에셋: /Game/WH/PCG/Data/DA_WHDungeonConfig  (PCG_DUNGEON_INTEGRATION_v2.md §8)
 */
UCLASS(BlueprintType)
class PROJECTWH_API UWHDungeonConfigData : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 이 층 모드로 생성기에 넘길 구성: 시작 방 → 모드 방들 → 모드 앞 방들 → 화톳불 방 */
	FDungeonLayoutStruct MakeLayout(const UWHFloorModeData* Mode) const;

	// ── 공통 방 ──

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<ADungeonRoomBase> StartRoomClass;

	/** 모든 층의 마지막 방 */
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

	// ── 층 모드 후보 (시드로 선택) ──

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
