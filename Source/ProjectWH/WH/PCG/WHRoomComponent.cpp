#include "WHRoomComponent.h"
#include "WHRoomClearRule.h"
#include "Components/BoxComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Rooms/DungeonRoomBase.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Core/Message/WHMessageTags.h"

UWHRoomComponent::UWHRoomComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UWHRoomComponent::BeginPlay()
{
	Super::BeginPlay();

	ADungeonRoomBase* Room = Cast<ADungeonRoomBase>(GetOwner());
	if (!Room || !Room->HasAuthority() || !Room->OverlapVolume)
	{
		return;
	}

	// OverlapVolume은 원래 방끼리 겹침 검사(WorldDynamic)만 한다 — 서버에서만 폰 감지를 추가
	Room->OverlapVolume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Room->OverlapVolume->OnComponentBeginOverlap.AddDynamic(this, &UWHRoomComponent::OnRoomBeginOverlap);
}

void UWHRoomComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ClearRule && RoomState == EWHRoomStateType::Active)
	{
		ClearRule->EndRule();
	}

	// 방이 사라지면(다음 층 생성) 방 시작 후 스폰된 것도 같이 치운다
	for (const TWeakObjectPtr<AActor>& Actor : RoomActors)
	{
		if (Actor.IsValid())
		{
			Actor->Destroy();
		}
	}
	RoomActors.Reset();

	Super::EndPlay(EndPlayReason);
}

void UWHRoomComponent::InitRoom(bool bInLockedRooms, const TArray<AActor*>& InMonsters)
{
	bInitialized = true;
	bLockedRooms = bInLockedRooms;
	RoomState = EWHRoomStateType::Unvisited;
	Monsters.Reset();
	for (AActor* Monster : InMonsters)
	{
		Monsters.Add(Monster);
	}
}

void UWHRoomComponent::StartRoom()
{
	if (!bInitialized || RoomState != EWHRoomStateType::Unvisited)
	{
		return;
	}

	RoomState = EWHRoomStateType::Active;
	UE_LOG(LogTemp, Log, TEXT("[WHRoom] %s started (%s)"), *GetNameSafe(GetOwner()), *UEnum::GetValueAsString(RoomType));
	BroadcastRoomMessage(WHMessageTags::Room_Started);
	OnRoomStateChanged.Broadcast(this);

	// 뚫린 통로 층은 들어오는 것 자체가 돌파
	if (!bLockedRooms || !ClearRule)
	{
		ClearRoom();
		return;
	}
	ClearRule->BeginRule();
}

void UWHRoomComponent::ClearRoom()
{
	if (RoomState != EWHRoomStateType::Active)
	{
		return;
	}

	RoomState = EWHRoomStateType::Cleared;
	if (ClearRule)
	{
		ClearRule->EndRule();
	}

	UE_LOG(LogTemp, Log, TEXT("[WHRoom] %s cleared"), *GetNameSafe(GetOwner()));
	BroadcastRoomMessage(WHMessageTags::Room_Cleared);
	OnRoomStateChanged.Broadcast(this);
}

TArray<AActor*> UWHRoomComponent::GetRoomMonsters() const
{
	TArray<AActor*> Result;
	for (const TWeakObjectPtr<AActor>& Monster : Monsters)
	{
		Result.Add(Monster.Get());
	}
	return Result;
}

void UWHRoomComponent::AddRoomActor(AActor* Actor)
{
	if (Actor)
	{
		RoomActors.Add(Actor);
	}
}

TArray<APlayerState*> UWHRoomComponent::GetPlayersInRoom() const
{
	TArray<APlayerState*> Players;
	const ADungeonRoomBase* Room = Cast<ADungeonRoomBase>(GetOwner());
	if (!Room || !Room->OverlapVolume)
	{
		return Players;
	}

	TArray<AActor*> Overlapping;
	Room->OverlapVolume->GetOverlappingActors(Overlapping, AWHCharacter::StaticClass());
	for (AActor* Actor : Overlapping)
	{
		const AWHCharacter* Character = Cast<AWHCharacter>(Actor);
		if (Character && !Character->IsDead() && Character->GetPlayerState())
		{
			Players.Add(Character->GetPlayerState());
		}
	}
	return Players;
}

void UWHRoomComponent::BroadcastRoomMessage(FGameplayTag Channel) const
{
	FWHRoomMessageStruct Message;
	Message.Room = GetOwner();
	Message.RoomType = RoomType;
	for (APlayerState* Player : GetPlayersInRoom())
	{
		Message.Players.Add(Player);
	}
	WHMessageTags::Broadcast(this, Channel, Message);
}

void UWHRoomComponent::OnRoomBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	const APawn* Pawn = Cast<APawn>(OtherActor);
	APlayerState* Player = Pawn ? Pawn->GetPlayerState() : nullptr;
	if (!Player)
	{
		return; // 몬스터 등
	}

	bool bAlreadyVisited = false;
	VisitedPlayers.Add(Player, &bAlreadyVisited);

	UE_LOG(LogTemp, Log, TEXT("[WHRoom] %s entered %s (%s, first=%d)"), *Player->GetPlayerName(), *GetNameSafe(GetOwner()),
		*UEnum::GetValueAsString(RoomType), !bAlreadyVisited);

	FWHRoomEnteredMessageStruct Message;
	Message.Room = GetOwner();
	Message.RoomType = RoomType;
	Message.Player = Player;
	Message.bFirstVisitByPlayer = !bAlreadyVisited;
	WHMessageTags::Broadcast(this, WHMessageTags::Room_Entered, Message);

	// 뚫린 통로 층: 문이 없으니 누가 처음 들어오면 방 시작(= 곧바로 클리어)
	if (bInitialized && !bLockedRooms)
	{
		StartRoom();
	}
}
