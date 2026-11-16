#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHRoomTypes.h"
#include "WHFloorMapComponent.generated.h"

class UWHFloorMapComponent;

/** 층 지도의 방 하나. 배열 인덱스 = 생성기 노드 ID */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHFloorMapNodeStruct
{
	GENERATED_BODY()

	/** 0 = 시작방 줄, 위로 갈수록 커진다 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Map")
	int32 Row = 0;

	/** 줄 안에서 왼쪽부터 순서 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Map")
	int32 Column = 0;

	/** 방 BP의 방 종류. 미지로 가려진 동안은 의미 없는 값 (서버만 실제 종류를 안다) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Map")
	EWHRoomType RoomType = EWHRoomType::Normal;

	/** 들어가기 전까지 물음표로 가린 방 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Map")
	bool bUnknown = false;
};

/** 아래 줄 방에서 바로 위 줄 방으로 가는 길 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHFloorMapEdgeStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Map")
	int32 From = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Map")
	int32 To = INDEX_NONE;
};

/** Message.Map.Updated (각 머신 로컬: 서버는 값을 바꿀 때, 클라는 OnRep에서) */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHFloorMapUpdatedMessageStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Map")
	TObjectPtr<UWHFloorMapComponent> FloorMap = nullptr;
};

/**
 * 이번 층의 방 연결도와 파티 진행 상태 (AWHGameState에 붙는다). 서버가 만들고 복제, 지도 위젯은 받은 값만 그린다.
 * - 층 시작: UWHRoomProgression이 SetGraph (미지로 가릴 방은 실제 종류를 서버에만 둔다)
 * - 방에 들어감(Active): 지나온 경로에 추가, 미지였으면 공개
 * - 현재 방 클리어: bCurrentRoomCleared
 * 값이 바뀌면 GMR Message.Map.Updated.
 */
UCLASS(ClassGroup = (WH))
class PROJECTWH_API UWHFloorMapComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHFloorMapComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 서버: 새 층 그래프. HiddenRealTypes = 미지로 가린 노드 ID → 실제 종류 */
	void SetGraph(TArray<FWHFloorMapNodeStruct>&& InNodes, TArray<FWHFloorMapEdgeStruct>&& InEdges, TMap<int32, EWHRoomType>&& InHiddenRealTypes);

	/** 서버: 파티가 이 노드 방에 들어감 */
	void NotifyRoomEntered(int32 NodeId);

	/** 서버: 이 노드 방이 클리어됨 (현재 방일 때만 반영) */
	void NotifyRoomCleared(int32 NodeId);

	const TArray<FWHFloorMapNodeStruct>& GetNodes() const { return Nodes; }
	const TArray<FWHFloorMapEdgeStruct>& GetEdges() const { return Edges; }

	/** 지나온 노드 ID (마지막 = 현재 방) */
	const TArray<int32>& GetVisitedPath() const { return VisitedPath; }

	bool IsCurrentRoomCleared() const { return bCurrentRoomCleared; }

private:
	UFUNCTION()
	void OnRep_FloorMap();

	void BroadcastUpdated();

	UPROPERTY(ReplicatedUsing = OnRep_FloorMap)
	TArray<FWHFloorMapNodeStruct> Nodes;

	UPROPERTY(ReplicatedUsing = OnRep_FloorMap)
	TArray<FWHFloorMapEdgeStruct> Edges;

	UPROPERTY(ReplicatedUsing = OnRep_FloorMap)
	TArray<int32> VisitedPath;

	UPROPERTY(ReplicatedUsing = OnRep_FloorMap)
	bool bCurrentRoomCleared = false;

	/** 서버 전용: 가린 방의 실제 종류 */
	TMap<int32, EWHRoomType> HiddenRealTypes;
};
