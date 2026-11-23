#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Generation/Struct/DungeonLayoutStruct.h"
#include "WHFloorModeData.generated.h"

class ADungeonRoomBase;
class UDungeonRoomSet;
class UDungeonContentSet;
class ADungeonPortal;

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

	/** 이 층의 시작 방. 비어 있으면 던전 생성에 실패한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<ADungeonRoomBase> StartRoomClass;

	/** 이 층의 화톳불 방. 비어 있으면 던전 생성에 실패한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms")
	TSubclassOf<ADungeonRoomBase> BonfireRoomClass;

	/** 중간 방 부품 목록 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Rooms")
	TObjectPtr<UDungeonRoomSet> RoomSet;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Portal Graph", meta=(ClampMin="0"))
	int32 IntermediateRoomCount = 5;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Portal Graph", meta=(ClampMin="1", ClampMax="2"))
	int32 MaxPortalsPerRoom = 2;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Portal Graph", meta=(ClampMin="1"))
	int32 MaxNodesPerDepth = 4;
	/** 시작방 다음 첫 중간 줄을 방 2개로 고정한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Portal Graph")
	bool bForceFirstBranch = true;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Portal Graph", meta=(ClampMin="0.0", ClampMax="1.0"))
	float BranchChance = 0.5f;
	/** 이후 중간 줄의 노드가 이전 줄보다 1개 줄어들 확률. 최소 1개를 유지한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Portal Graph", meta=(ClampMin="0.0", ClampMax="1.0"))
	float ConvergeChance = 0.25f;
	/** 노드 4개인 중간 줄이 다음 줄에서 3개로 줄어들 확률. 나머지는 4개 유지. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Portal Graph", meta=(ClampMin="0.0", ClampMax="1.0"))
	float FourNodeConvergeChance = 0.75f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Portal Graph")
	TArray<FDungeonPortalStyle> PortalStyles;

	/** 지도에서 들어가기 전까지 물음표로 가릴 중간 방 수 (층마다 무작위) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Unknown Room", meta=(ClampMin="0"))
	int32 UnknownRoomCount = 2;

	/** 미지로 가린 방으로 향하는 포탈 BP. 비우면 실제 방 종류에 맞는 Portal Style을 사용한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Unknown Room")
	TSubclassOf<ADungeonPortal> UnknownRoomPortalClass;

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
