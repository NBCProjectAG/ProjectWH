#include "WHRoomComponent.h"
#include "Components/BoxComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Rooms/DungeonRoomBase.h"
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
}
