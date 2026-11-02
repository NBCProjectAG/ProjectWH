#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Generation/Struct/DungeonLayoutStruct.h"
#include "WHFloorModeData.generated.h"

class ADungeonRoomBase;
class UDungeonRoomSet;
class UDungeonContentSet;

/** 방을 지나가는 방식 */
UENUM(BlueprintType)
enum class EWHRoomProgressionType : uint8
{
	// 문: 방을 클리어하기 전엔 닫힘. 안 간 방은 문 앞 카운트다운 → 전원 순간이동 (결투/섬멸)
	LockedRooms,
	// 뚫린 통로: 잠금 없음, 방에 처음 들어가면 클리어 (생존)
	OpenPassages
};

/**
 * 층 모드(결투/생존/섬멸 ...) 하나. 장별 후보 목록에 등록한다.
 * 에셋: /Game/WH/PCG/Modes/DA_WHFloorMode_*  (PCG_DUNGEON_INTEGRATION_v2.md §3)
 */
UCLASS(BlueprintType)
class PROJECTWH_API UWHFloorModeData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mode")
	FText DisplayName;

	/** Optional theme override. If unset, use this chapter's start room. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<ADungeonRoomBase> StartRoomClass;

	/** Optional theme override. If unset, use this chapter's bonfire room. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<ADungeonRoomBase> BonfireRoomClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mode")
	EWHRoomProgressionType Progression = EWHRoomProgressionType::LockedRooms;

	/** 화톳불 방 입구 카운트다운은 층의 모든 방을 클리어해야 시작된다 (섬멸) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mode", meta = (EditCondition = "Progression == EWHRoomProgressionType::LockedRooms"))
	bool bRequireAllRoomsClearedForBonfire = false;

	/** 중간 방 부품 목록 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms")
	TObjectPtr<UDungeonRoomSet> RoomSet;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms", meta = (ClampMin = "0"))
	int32 RoomCount = 10;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Portal Graph", meta=(ClampMin="0"))
	int32 IntermediateRoomCount = 5;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Portal Graph", meta=(ClampMin="1", ClampMax="2"))
	int32 MaxPortalsPerRoom = 2;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Portal Graph", meta=(ClampMin="1"))
	int32 MaxNodesPerDepth = 4;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Portal Graph", meta=(ClampMin="0.0", ClampMax="1.0"))
	float BranchChance = 0.5f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Portal Graph")
	TArray<FDungeonPortalStyle> PortalStyles;

	/** 화톳불 방 바로 앞에 순서대로 붙는 방 (결투 = 보스 방) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms")
	TArray<TSubclassOf<ADungeonRoomBase>> PreBonfireRooms;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Content")
	TObjectPtr<UDungeonContentSet> MonsterSet;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Content")
	TObjectPtr<UDungeonContentSet> TreasureSet;

	/** 기존 함정 목록. FloorTrapSet이 비어 있을 때 바닥 Zone에서 사용한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Content")
	TObjectPtr<UDungeonContentSet> TrapSet;

	/** 바닥 함정 목록. 비어 있으면 기존 TrapSet을 사용한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Content")
	TObjectPtr<UDungeonContentSet> FloorTrapSet;

	/** 벽 함정 목록. 벽 Zone은 이 목록 또는 Zone의 TrapSetOverride를 사용한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Content")
	TObjectPtr<UDungeonContentSet> WallTrapSet;

	/** 보물/함정 구역 하나에 무언가 나올 확률. 몬스터 구역은 Min/Max Spawn Count 사용 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Content", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LocalContentSpawnChance = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Content")
	TObjectPtr<UDungeonContentSet> PuzzleSet;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Content", meta = (ClampMin = "0"))
	int32 PuzzleCount = 1;

	/** 일반 방 비밀상인 (시작 방 상인과 별개 — DA_WHDungeonConfig) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Content")
	TObjectPtr<UDungeonContentSet> SecretMerchantSet;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Content", meta = (ClampMin = "0"))
	int32 SecretMerchantCount = 1;
};
