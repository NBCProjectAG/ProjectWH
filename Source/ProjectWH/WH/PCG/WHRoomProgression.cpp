#include "WHRoomProgression.h"
#include "Engine/World.h"
#include "WHDungeonConfigData.h"
#include "WHFloorModeData.h"
#include "WHRoomComponent.h"
#include "RoomTraps/WHRoomTrapBase.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Connectors/DungeonDoor.h"
#include "Connectors/DungeonPortal.h"
#include "Generation/DungeonGenerator.h"
#include "Rooms/DungeonRoomBase.h"
#include "WHFloorMapComponent.h"
#include "WHRoomSpotComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Core/WHGameMode.h"
#include "WH/Core/WHGameState.h"
#include "WH/Core/WHPlayerController.h"
#include "WH/Interaction/WHBonfire.h"
#include "TimerManager.h"

namespace
{
	constexpr float CountdownTickInterval = 0.2f;
	/** 다음 방 입구에서 방 안쪽으로 얼마나 들어가 세우는지 */
	constexpr float EntryDistance = 250.f;
	constexpr float SideSpacing = 150.f;

	UWHRoomComponent* GetRoomComponent(const AActor* RoomActor)
	{
		return RoomActor ? RoomActor->FindComponentByClass<UWHRoomComponent>() : nullptr;
	}
}

float UWHRoomProgression::GetSideOffset(int32 Index)
{
	return ((Index + 1) / 2) * SideSpacing * (Index % 2 ? 1.f : -1.f);
}

void UWHRoomProgression::Start(ADungeonGenerator* Generator, const UWHFloorModeData* Mode, const UWHDungeonConfigData* Config)
{
	bPortalGraph = Generator->Layout.bUsePortalGraph;
	CountdownSeconds = Config->RoomAdvanceCountdownSeconds;
	FadeSeconds = Config->RoomTransitionFadeSeconds;
	Connections = Generator->GetConnections();
	for (ADungeonRoomBase* NodeRoom : Generator->GetRooms()) NodeRooms.Add(NodeRoom);
	if (bPortalGraph)
	{
		BuildFloorMap(Generator, Mode);
	}

	for (ADungeonRoomBase* RoomActor : Generator->GetRooms())
	{
		UWHRoomComponent* Room = GetRoomComponent(RoomActor);
		if (!Room)
		{
			UE_LOG(LogTemp, Error, TEXT("[WHRoomProgression] %s has no UWHRoomComponent — it can never be cleared"), *GetNameSafe(RoomActor));
			continue;
		}
		Room->InitRoom(Generator->GetRoomContent(RoomActor, EDungeonContentCategoryType::Monster));
		for (AActor* TrapActor : Generator->GetRoomContent(RoomActor, EDungeonContentCategoryType::Trap))
		{
			if (AWHRoomTrapBase* Trap = Cast<AWHRoomTrapBase>(TrapActor))
			{
				Trap->BindToRoom(Room);
			}
		}
		Room->OnRoomStateChanged.AddUObject(this, &UWHRoomProgression::HandleRoomStateChanged);
		Room->OnRoomCombatStarted.AddUObject(this, &UWHRoomProgression::HandleRoomCombatStarted);
		Rooms.Add(Room);
	}

	GetWorld()->GetTimerManager().SetTimer(CountdownTimerHandle, this, &UWHRoomProgression::TickCountdown, CountdownTickInterval, true);
}

void UWHRoomProgression::Stop()
{
	UWorld* World = GetWorld();
	if (World)
	{
		World->GetTimerManager().ClearTimer(CountdownTimerHandle);
		World->GetTimerManager().ClearTimer(AdvanceTimerHandle);
	}

	for (const TWeakObjectPtr<UWHRoomComponent>& Room : Rooms)
	{
		if (Room.IsValid())
		{
			Room->OnRoomStateChanged.RemoveAll(this);
			Room->OnRoomCombatStarted.RemoveAll(this);
		}
	}
	Rooms.Reset();
	NodeRooms.Reset();

	// 암전 도중 층이 끝나면(전멸 등) 화면/입력을 풀어 준다
	if (AdvancingConnection != INDEX_NONE)
	{
		ReleaseAdvancingPlayers(true);
		AdvancingConnection = INDEX_NONE;
	}
	CountdownConnection = INDEX_NONE;
	AdvanceEndTimeSeconds = -1.0f;
}

void UWHRoomProgression::BuildFloorMap(const ADungeonGenerator* Generator, const UWHFloorModeData* Mode) const
{
	const AWHGameState* GS = GetWorld()->GetGameState<AWHGameState>();
	UWHFloorMapComponent* FloorMap = GS ? GS->GetFloorMapComponent() : nullptr;
	if (!FloorMap)
	{
		return;
	}

	const int32 NodeCount = NodeRooms.Num();
	TArray<FWHFloorMapEdgeStruct> Edges;
	for (const FDungeonConnectionStruct& Connection : Connections)
	{
		FWHFloorMapEdgeStruct& Edge = Edges.AddDefaulted_GetRef();
		Edge.From = NodeRooms.IndexOfByKey(Connection.FromRoom.Get());
		Edge.To = NodeRooms.IndexOfByKey(Connection.ToRoom.Get());
	}

	// 줄 = 시작방(노드 0)에서 몇 칸 위인가. 포탈 그래프는 바로 위 줄로만 이어진다
	TArray<int32> Rows;
	Rows.Init(INDEX_NONE, NodeCount);
	if (NodeCount > 0)
	{
		Rows[0] = 0;
	}
	for (bool bChanged = true; bChanged;)
	{
		bChanged = false;
		for (const FWHFloorMapEdgeStruct& Edge : Edges)
		{
			if (Rows.IsValidIndex(Edge.From) && Rows.IsValidIndex(Edge.To) && Rows[Edge.From] != INDEX_NONE && Rows[Edge.To] == INDEX_NONE)
			{
				Rows[Edge.To] = Rows[Edge.From] + 1;
				bChanged = true;
			}
		}
	}

	// 줄 안 순서 = 생성기가 그 줄에 놓은 순서 (노드 ID 순)
	TArray<FWHFloorMapNodeStruct> Nodes;
	TArray<int32> HideCandidates;
	TMap<int32, int32> NextColumnByRow;
	for (int32 NodeId = 0; NodeId < NodeCount; ++NodeId)
	{
		FWHFloorMapNodeStruct& Node = Nodes.AddDefaulted_GetRef();
		Node.Row = Rows[NodeId];
		Node.Column = NextColumnByRow.FindOrAdd(Node.Row)++;

		const UWHRoomComponent* Room = GetRoomComponent(NodeRooms[NodeId].Get());
		Node.RoomType = Room ? Room->GetRoomType() : EWHRoomType::Normal;
		if (Node.RoomType == EWHRoomType::Normal || Node.RoomType == EWHRoomType::Gimmick || Node.RoomType == EWHRoomType::Rest)
		{
			HideCandidates.Add(NodeId);
		}
	}

	// 미지: 중간 방 중 층마다 무작위로 몇 개를 들어가기 전까지 가린다 (같은 시드면 같은 방)
	TMap<int32, EWHRoomType> Hidden;
	FRandomStream Stream = GS->MakeRunStream(TEXT("FloorMapUnknown"), GS->GetCurrentFloor());
	for (int32 Count = 0; Count < Mode->UnknownRoomCount && !HideCandidates.IsEmpty(); ++Count)
	{
		const int32 NodeId = HideCandidates[Stream.RandRange(0, HideCandidates.Num() - 1)];
		HideCandidates.Remove(NodeId);
		Hidden.Add(NodeId, Nodes[NodeId].RoomType);
		Nodes[NodeId].RoomType = EWHRoomType::Normal;
		Nodes[NodeId].bUnknown = true;
	}

	FloorMap->SetGraph(MoveTemp(Nodes), MoveTemp(Edges), MoveTemp(Hidden));
}

void UWHRoomProgression::HandleRoomStateChanged(UWHRoomComponent* Room)
{
	if (bPortalGraph)
	{
		const AWHGameState* GS = GetWorld()->GetGameState<AWHGameState>();
		const int32 NodeId = NodeRooms.IndexOfByKey(Room->GetOwner());
		if (UWHFloorMapComponent* FloorMap = GS ? GS->GetFloorMapComponent() : nullptr)
		{
			if (Room->GetRoomState() == EWHRoomStateType::Active)
			{
				FloorMap->NotifyRoomEntered(NodeId);
			}
			else if (Room->GetRoomState() == EWHRoomStateType::Cleared)
			{
				FloorMap->NotifyRoomCleared(NodeId);
			}
		}
	}

	if (Room->GetRoomState() == EWHRoomStateType::Cleared)
	{
		if (AWHGameState* GS = GetWorld()->GetGameState<AWHGameState>())
		{
			GS->SetMusicState(EWHMusicStateType::Explore);
		}
	}

	if (Room->GetRoomState() == EWHRoomStateType::Active && Room->GetRoomType() == EWHRoomType::Bonfire)
	{
		// 이 호출로 층이 끝나(Bonfire 전이) Stop()이 불릴 수 있다 — 이후엔 이 방에 대해 더 할 일이 없다
		NotifyBonfireRoomReached(Room);
		return;
	}

	if (Room->GetRoomState() != EWHRoomStateType::Cleared)
	{
		return;
	}

	RefreshDoors();
}

void UWHRoomProgression::HandleRoomCombatStarted(UWHRoomComponent* Room)
{
	// 일반 전투방은 방 시작 때, 기믹방은 상호작용으로 몬스터가 나올 때 온다
	if (AWHGameState* GS = GetWorld()->GetGameState<AWHGameState>())
	{
		GS->SetMusicState(Room->GetRoomType() == EWHRoomType::Boss ? EWHMusicStateType::Boss : EWHMusicStateType::Combat);
	}
}

void UWHRoomProgression::NotifyBonfireRoomReached(const UWHRoomComponent* Room) const
{
	// 부활 기준/컷신 원점이 될 화톳불 = 화톳불 방 BP에 Child Actor로 넣은 AWHBonfire
	TArray<AActor*> Children;
	Room->GetOwner()->GetAllChildActors(Children);
	AWHBonfire* Bonfire = nullptr;
	for (AActor* Child : Children)
	{
		Bonfire = Cast<AWHBonfire>(Child);
		if (Bonfire)
		{
			break;
		}
	}

	const TArray<APlayerState*> Players = Room->GetPlayersInRoom();
	const TArray<AWHCharacter*> Living = GetLivingCharacters();
	APlayerState* FirstEntrant = Players.Num() > 0 ? Players[0] : (Living.Num() > 0 ? Living[0]->GetPlayerState() : nullptr);

	AWHGameMode* GameMode = GetWorld()->GetAuthGameMode<AWHGameMode>();
	if (GameMode && FirstEntrant)
	{
		UE_LOG(LogTemp, Log, TEXT("[WHRoomProgression] Bonfire room reached (%s)"), *GetNameSafe(Bonfire));
		GameMode->NotifyBonfireRoomEntered(FirstEntrant, Bonfire);
	}
}

void UWHRoomProgression::RefreshDoors()
{
	for (const FDungeonConnectionStruct& Connection : Connections)
	{
		if (ADungeonPortal* Portal = Cast<ADungeonPortal>(Connection.Connector))
		{
			const UWHRoomComponent* FromRoom = GetRoomComponent(Connection.FromRoom);
			const UWHRoomComponent* ToRoom = GetRoomComponent(Connection.ToRoom);
			Portal->SetActive(FromRoom && ToRoom
				&& FromRoom->GetRoomState() == EWHRoomStateType::Cleared
				&& ToRoom->GetRoomState() == EWHRoomStateType::Unvisited);
			continue;
		}
		ADungeonDoor* Door = Cast<ADungeonDoor>(Connection.Connector);
		ADungeonDoor* BackDoor = Cast<ADungeonDoor>(Connection.BackConnector);
		const UWHRoomComponent* From = GetRoomComponent(Connection.FromRoom);
		const UWHRoomComponent* To = GetRoomComponent(Connection.ToRoom);
		if ((!Door && !BackDoor) || !From || !To)
		{
			continue;
		}

		// 안 간 방의 문은 열리지 않는다 — 넘어가는 건 항상 순간이동
		const bool bFromCleared = From->GetRoomState() == EWHRoomStateType::Cleared;
		const bool bToCleared = To->GetRoomState() == EWHRoomStateType::Cleared;
		if (Door)
		{
			Door->SetChildActorEffectsEnabled(bFromCleared);
			Door->SetOpen(bFromCleared && bToCleared);
		}
		if (BackDoor)
		{
			BackDoor->SetChildActorEffectsEnabled(bToCleared);
			BackDoor->SetOpen(bFromCleared && bToCleared);
		}
	}
}

UWHRoomComponent* UWHRoomProgression::GetAdvanceTarget(const FDungeonConnectionStruct& Connection) const
{
	UWHRoomComponent* From = GetRoomComponent(Connection.FromRoom);
	UWHRoomComponent* To = GetRoomComponent(Connection.ToRoom);
	if (bPortalGraph)
	{
		const ADungeonPortal* Portal = Cast<ADungeonPortal>(Connection.Connector);
		To = Portal && NodeRooms.IsValidIndex(Portal->TargetNodeId)
			? GetRoomComponent(NodeRooms[Portal->TargetNodeId].Get()) : nullptr;
		return Portal && Portal->bActive && From && To && To->GetOwner() == Connection.ToRoom
			&& From->GetRoomState() == EWHRoomStateType::Cleared
			&& To->GetRoomState() == EWHRoomStateType::Unvisited ? To : nullptr;
	}
	if (!From || !To || !Cast<ADungeonDoor>(Connection.Connector))
	{
		return nullptr;
	}

	if (From->GetRoomState() == EWHRoomStateType::Cleared && To->GetRoomState() == EWHRoomStateType::Unvisited)
	{
		return To;
	}
	if (To->GetRoomState() == EWHRoomStateType::Cleared && From->GetRoomState() == EWHRoomStateType::Unvisited)
	{
		return From;
	}
	return nullptr;
}

void UWHRoomProgression::TickCountdown()
{
	if (AdvancingConnection != INDEX_NONE)
	{
		return;
	}

	const TArray<AWHCharacter*> Living = GetLivingCharacters();
	const bool bRoomInProgress = Rooms.ContainsByPredicate(
	[](const TWeakObjectPtr<UWHRoomComponent>& Room)
{
	return Room.IsValid()
		&& (Room->GetRoomState() == EWHRoomStateType::Active
			|| Room->IsAwaitingStartTrigger());
});

	if (CountdownConnection != INDEX_NONE)
	{
		const FDungeonConnectionStruct& Connection = Connections[CountdownConnection];
		const int32 AtDoor = (bRoomInProgress || !GetAdvanceTarget(Connection))
			? 0 : (bPortalGraph ? CountPlayersAtPortal(Cast<ADungeonPortal>(Connection.Connector), Living)
				: CountPlayersAtDoor(Cast<ADungeonDoor>(Connection.Connector), Living));

		// 문 앞이 비면 취소 — 다른 방으로 먼저 가기로 바꿀 수 있게
		if (AtDoor == 0)
		{
			SetCountdown(INDEX_NONE);
		}
		else if (AtDoor >= Living.Num() || GetServerTime() >= AdvanceEndTimeSeconds)
		{
			BeginAdvance(CountdownConnection);
		}
		return;
	}

	if (bRoomInProgress || Living.Num() == 0)
	{
		return;
	}

	for (int32 i = 0; i < Connections.Num(); ++i)
	{
		if (GetAdvanceTarget(Connections[i]) && (bPortalGraph
			? CountPlayersAtPortal(Cast<ADungeonPortal>(Connections[i].Connector), Living)
			: CountPlayersAtDoor(Cast<ADungeonDoor>(Connections[i].Connector), Living)) > 0)
		{
			SetCountdown(i);
			return;
		}
	}
}

void UWHRoomProgression::SetCountdown(int32 ConnectionIndex)
{
	CountdownConnection = ConnectionIndex;
	AdvanceEndTimeSeconds = ConnectionIndex == INDEX_NONE ? -1.0f : GetServerTime() + CountdownSeconds;
	UE_LOG(LogTemp, Log, TEXT("[WHRoomProgression] Countdown %s"), ConnectionIndex == INDEX_NONE ? TEXT("cancelled")
		: *FString::Printf(TEXT("started at door %d (%.0fs)"), ConnectionIndex, CountdownSeconds));
	OnAdvanceCountdownChanged.Broadcast();
}

int32 UWHRoomProgression::CountPlayersAtDoor(const ADungeonDoor* Door, const TArray<AWHCharacter*>& Living) const
{
	int32 Count = 0;
	for (const AWHCharacter* Character : Living)
	{
		if (Door && Door->TriggerVolume->IsOverlappingActor(Character))
		{
			++Count;
		}
	}
	return Count;
}

int32 UWHRoomProgression::CountPlayersAtPortal(const ADungeonPortal* Portal, const TArray<AWHCharacter*>& Living) const
{
	int32 Count = 0;
	for (const AWHCharacter* Character : Living)
	{
		if (Portal && Portal->bActive && Portal->TriggerVolume->IsOverlappingActor(Character)) ++Count;
	}
	return Count;
}

void UWHRoomProgression::BeginAdvance(int32 ConnectionIndex)
{
	UWHRoomComponent* Target = GetAdvanceTarget(Connections[ConnectionIndex]);
	if (!Target)
	{
		return;
	}

	CountdownConnection = INDEX_NONE;
	AdvanceEndTimeSeconds = -1.0f;
	OnAdvanceCountdownChanged.Broadcast();
	AdvancingConnection = ConnectionIndex;
	AdvanceTarget = Target;

	AdvancingCharacters.Reset();
	for (AWHCharacter* Character : GetLivingCharacters())
	{
		AdvancingCharacters.Add(Character);
		if (APlayerController* PC = Cast<APlayerController>(Character->GetController()))
		{
			PC->ClientIgnoreMoveInput(true);
			PC->ClientSetCameraFade(true, FColor::Black, FVector2D(0.f, 1.f), FadeSeconds, false, true);
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[WHRoomProgression] Moving %d player(s) into %s"), AdvancingCharacters.Num(), *GetNameSafe(Target->GetOwner()));
	GetWorld()->GetTimerManager().SetTimer(AdvanceTimerHandle, this, &UWHRoomProgression::TeleportIntoTarget, FMath::Max(FadeSeconds, KINDA_SMALL_NUMBER), false);
}

void UWHRoomProgression::PlaceInsideRoom(const FDungeonConnectionStruct& Connection, const UWHRoomComponent* Target, const TArray<AWHCharacter*>& Characters) const
{
	if (bPortalGraph)
	{
		const ADungeonRoomBase* Room = Cast<ADungeonRoomBase>(Target->GetOwner());
		if (!Room) return;
		const TArray<UWHRoomSpotComponent*> Spots = UWHRoomSpotComponent::FindSpots(Room, EWHRoomSpotType::PlayerSpot);
		const FTransform Arrival = Spots.IsEmpty() ? FTransform(Room->GetActorRotation(),
			Room->GetActorTransform().TransformPosition(FVector(Room->RoomDimensions.Depth * 0.5f, 0.f, 0.f)))
			: Spots[0]->GetComponentTransform();
		int32 Index = 0;
		for (AWHCharacter* Character : Characters)
		{
			const FVector Location = Arrival.GetLocation() + Arrival.GetRotation().GetRightVector() * GetSideOffset(Index++)
				+ FVector(0.f, 0.f, Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			const FRotator Facing = Arrival.GetRotation().Rotator();
			if (!Character->TeleportTo(Location, Facing)) Character->TeleportTo(Location, Facing, false, true);
			if (APlayerController* PC = Cast<APlayerController>(Character->GetController())) PC->ClientSetRotation(Facing);
		}
		return;
	}
	// Opening은 FromRoom → ToRoom 방향. 반대로 가는 거면 뒤집는다
	FVector Forward = Connection.Opening.GetRotation().GetForwardVector();
	if (Target->GetOwner() != Connection.ToRoom)
	{
		Forward = -Forward;
	}
	Forward = Forward.GetSafeNormal2D();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	const FRotator Facing = Forward.Rotation();
	const FVector Base = Connection.Opening.GetLocation() + Forward * EntryDistance;

	int32 Index = 0;
	for (AWHCharacter* Character : Characters)
	{
		const FVector Location = Base + Right * GetSideOffset(Index++)
			+ FVector(0.f, 0.f, Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		if (!Character->TeleportTo(Location, Facing))
		{
			Character->TeleportTo(Location, Facing, false, true);
		}

		if (APlayerController* PC = Cast<APlayerController>(Character->GetController()))
		{
			PC->ClientSetRotation(Facing);
		}
	}
}

bool UWHRoomProgression::StartAtBonfireRoom()
{
	for (const TWeakObjectPtr<UWHRoomComponent>& WeakRoom : Rooms)
	{
		UWHRoomComponent* Room = WeakRoom.Get();
		if (!Room || Room->GetRoomType() != EWHRoomType::Bonfire)
		{
			continue;
		}

		const FDungeonConnectionStruct* Entrance = Connections.FindByPredicate([Room](const FDungeonConnectionStruct& Connection)
		{
			return Connection.ToRoom == Room->GetOwner() || Connection.FromRoom == Room->GetOwner();
		});
		if (!Entrance)
		{
			return false;
		}

		PlaceInsideRoom(*Entrance, Room, GetLivingCharacters());
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			if (AWHPlayerController* PC = Cast<AWHPlayerController>(It->Get()))
			{
				PC->SetActiveTorchRoom(Room->GetOwner());
			}
		}
		// 시작하면 HandleRoomStateChanged → 층 클리어 → Bonfire 전이
		Room->StartRoom();
		return true;
	}
	return false;
}

void UWHRoomProgression::TeleportIntoTarget()
{
	const FDungeonConnectionStruct& Connection = Connections[AdvancingConnection];
	const UWHRoomComponent* Target = AdvanceTarget.Get();
	if (!Target)
	{
		ReleaseAdvancingPlayers(true);
		AdvancingConnection = INDEX_NONE;
		return;
	}

	TArray<AWHCharacter*> Characters;
	for (const TWeakObjectPtr<AWHCharacter>& WeakCharacter : AdvancingCharacters)
	{
		if (AWHCharacter* Character = WeakCharacter.Get())
		{
			Characters.Add(Character);
		}
	}
	PlaceInsideRoom(Connection, Target, Characters);
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AWHPlayerController* PC = Cast<AWHPlayerController>(It->Get()))
		{
			PC->SetActiveTorchRoom(Target->GetOwner());
		}
	}

	for (const AWHCharacter* Character : Characters)
	{
		if (APlayerController* PC = Cast<APlayerController>(Character->GetController()))
		{
			PC->ClientSetCameraFade(true, FColor::Black, FVector2D(1.f, 0.f), FadeSeconds, false, false);
		}
	}

	GetWorld()->GetTimerManager().SetTimer(AdvanceTimerHandle, this, &UWHRoomProgression::FinishAdvance, FMath::Max(FadeSeconds, KINDA_SMALL_NUMBER), false);
}

void UWHRoomProgression::FinishAdvance()
{
	ReleaseAdvancingPlayers(false);
	AdvancingConnection = INDEX_NONE;

	// 화면이 밝아지는 순간 방 시작
	if (UWHRoomComponent* Target = AdvanceTarget.Get())
	{
		Target->StartRoom();
	}
	AdvanceTarget.Reset();
}

void UWHRoomProgression::ReleaseAdvancingPlayers(bool bClearFade)
{
	for (const TWeakObjectPtr<AWHCharacter>& Character : AdvancingCharacters)
	{
		APlayerController* PC = Character.IsValid() ? Cast<APlayerController>(Character->GetController()) : nullptr;
		if (!PC)
		{
			continue;
		}
		PC->ClientIgnoreMoveInput(false);
		if (bClearFade)
		{
			PC->ClientSetCameraFade(false);
		}
	}
	AdvancingCharacters.Reset();
}

TArray<AWHCharacter*> UWHRoomProgression::GetLivingCharacters() const
{
	TArray<AWHCharacter*> Living;
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (!GameState)
	{
		return Living;
	}

	for (const APlayerState* PS : GameState->PlayerArray)
	{
		AWHCharacter* Character = PS ? Cast<AWHCharacter>(PS->GetPawn()) : nullptr;
		if (Character && !Character->IsDead())
		{
			Living.Add(Character);
		}
	}
	return Living;
}

float UWHRoomProgression::GetServerTime() const
{
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	return GameState ? static_cast<float>(GameState->GetServerWorldTimeSeconds()) : GetWorld()->GetTimeSeconds();
}
