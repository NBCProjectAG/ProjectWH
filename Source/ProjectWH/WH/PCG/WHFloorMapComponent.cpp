#include "WHFloorMapComponent.h"

#include "GameFramework/GameplayMessageSubsystem.h"
#include "Net/UnrealNetwork.h"
#include "WH/Core/Message/WHMessageTags.h"

UWHFloorMapComponent::UWHFloorMapComponent()
{
	SetIsReplicatedByDefault(true);
}

void UWHFloorMapComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UWHFloorMapComponent, Nodes);
	DOREPLIFETIME(UWHFloorMapComponent, Edges);
	DOREPLIFETIME(UWHFloorMapComponent, VisitedPath);
	DOREPLIFETIME(UWHFloorMapComponent, bCurrentRoomCleared);
}

void UWHFloorMapComponent::SetGraph(TArray<FWHFloorMapNodeStruct>&& InNodes, TArray<FWHFloorMapEdgeStruct>&& InEdges, TMap<int32, EWHRoomType>&& InHiddenRealTypes)
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	Nodes = MoveTemp(InNodes);
	Edges = MoveTemp(InEdges);
	HiddenRealTypes = MoveTemp(InHiddenRealTypes);
	VisitedPath.Reset();
	bCurrentRoomCleared = false;
	BroadcastUpdated();
}

void UWHFloorMapComponent::NotifyRoomEntered(int32 NodeId)
{
	if (!GetOwner()->HasAuthority() || !Nodes.IsValidIndex(NodeId) || VisitedPath.Contains(NodeId))
	{
		return;
	}
	if (const EWHRoomType* RealType = HiddenRealTypes.Find(NodeId))
	{
		Nodes[NodeId].RoomType = *RealType;
		Nodes[NodeId].bUnknown = false;
		HiddenRealTypes.Remove(NodeId);
	}
	VisitedPath.Add(NodeId);
	bCurrentRoomCleared = false;
	BroadcastUpdated();
}

void UWHFloorMapComponent::NotifyRoomCleared(int32 NodeId)
{
	if (!GetOwner()->HasAuthority() || VisitedPath.IsEmpty() || VisitedPath.Last() != NodeId || bCurrentRoomCleared)
	{
		return;
	}
	bCurrentRoomCleared = true;
	BroadcastUpdated();
}

void UWHFloorMapComponent::OnRep_FloorMap()
{
	BroadcastUpdated();
}

void UWHFloorMapComponent::BroadcastUpdated()
{
	FWHFloorMapUpdatedMessageStruct Message;
	Message.FloorMap = this;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(WHMessageTags::Map_Updated, Message);
}
