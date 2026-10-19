//WHRoomStartTriggerComponent.cpp

#include "WHRoomStartTriggerComponent.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Rooms/DungeonRoomBase.h"
#include "TimerManager.h"

#include "WH/Characters/WHCharacter.h"
#include "WH/PCG/WHRoomComponent.h"

UWHRoomStartTriggerComponent::UWHRoomStartTriggerComponent()
{
    PrimaryComponentTick.bCanEverTick = false;

    InitBoxExtent(FVector(100.f, 500.f, 300.f));

    SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    SetCollisionObjectType(ECC_WorldDynamic);

    SetCollisionResponseToAllChannels(ECR_Ignore);
    SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);

    SetGenerateOverlapEvents(true);
    SetCanEverAffectNavigation(false);
    SetHiddenInGame(true);
}

void UWHRoomStartTriggerComponent::BeginPlay()
{
    Super::BeginPlay();

    AActor* Owner = GetOwner();

    // 시작 판정은 서버에서만 처리한다.
    if (!Owner || !Owner->HasAuthority())
    {
        SetCollisionEnabled(ECollisionEnabled::NoCollision);
        return;
    }

    UWHRoomComponent* Room =
        Owner->FindComponentByClass<UWHRoomComponent>();

    if (!Room)
    {
        UE_LOG(
            LogTemp,
            Error,
            TEXT("[방 시작 구역] %s에 WHRoomComponent가 없습니다."),
            *GetNameSafe(Owner));

        return;
    }

    if (!Room->IsStartTriggerRequired())
    {
        UE_LOG(
            LogTemp,
            Warning,
            TEXT("[방 시작 구역] %s의 Require Start Trigger를 켜야 합니다."),
            *GetNameSafe(Owner));

        return;
    }

    RoomComponent = Room;

    // 처음부터 구역 안에 배치된 플레이어도 확인한다.
    // 방 초기화 전에는 시작 요청이 거부되며 이후 다시 검사한다.
    GetWorld()->GetTimerManager().SetTimer(
        CheckTimerHandle,
        this,
        &ThisClass::CheckStartCondition,
        0.1f,
        true);
}

void UWHRoomStartTriggerComponent::EndPlay(
    const EEndPlayReason::Type EndPlayReason)
{
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(
            CheckTimerHandle);
    }

    PlayersSeenInside.Reset();

    Super::EndPlay(EndPlayReason);
}

bool UWHRoomStartTriggerComponent::IsEligiblePlayer(
    const AWHCharacter* Player) const
{
    if (!IsValid(Player)
        || Player->IsDead()
        || !Player->IsPlayerControlled())
    {
        return false;
    }

    const ADungeonRoomBase* RoomActor =
        Cast<ADungeonRoomBase>(GetOwner());

    if (!RoomActor || !RoomActor->OverlapVolume)
    {
        return false;
    }

    // 방 밖으로 나가거나 제거된 플레이어로 시작하지 않는다.
    return RoomActor->OverlapVolume->IsOverlappingComponent(
        Player->GetCapsuleComponent());
}

bool UWHRoomStartTriggerComponent::TryActivateRoom()
{
    UWHRoomComponent* Room = RoomComponent.Get();

    if (!Room || !Room->TryStartRoomFromTrigger())
    {
        return false;
    }

    GetWorld()->GetTimerManager().ClearTimer(
        CheckTimerHandle);

    UE_LOG(
        LogTemp,
        Log,
        TEXT("[방 시작 구역] %s: 시작 조건을 충족했습니다."),
        *GetNameSafe(GetOwner()));

    return true;
}

void UWHRoomStartTriggerComponent::CheckStartCondition()
{
    UWHRoomComponent* Room = RoomComponent.Get();

    if (!Room
        || Room->GetRoomState() != EWHRoomStateType::Unvisited)
    {
        GetWorld()->GetTimerManager().ClearTimer(
            CheckTimerHandle);

        return;
    }

    TArray<UPrimitiveComponent*> DetectedComponents;
    GetOverlappingComponents(DetectedComponents);

    TSet<TWeakObjectPtr<AWHCharacter>> CurrentPlayersInside;

    for (UPrimitiveComponent* Component : DetectedComponents)
    {
        AWHCharacter* Player = Component
            ? Cast<AWHCharacter>(Component->GetOwner())
            : nullptr;

        // 무기나 메시 대신 플레이어 캡슐만 판정한다.
        if (IsEligiblePlayer(Player)
            && Component == Player->GetCapsuleComponent())
        {
            CurrentPlayersInside.Add(
                TWeakObjectPtr<AWHCharacter>(Player));
        }
    }

    if (TriggerCondition ==
        EWHRoomStartTriggerConditionType::EnterArea)
    {
        if (!CurrentPlayersInside.IsEmpty())
        {
            TryActivateRoom();
        }

        return;
    }

    for (const TWeakObjectPtr<AWHCharacter>& Player
        : CurrentPlayersInside)
    {
        PlayersSeenInside.Add(Player);
    }

    for (auto It = PlayersSeenInside.CreateIterator(); It; ++It)
    {
        AWHCharacter* Player = It->Get();

        if (!IsEligiblePlayer(Player))
        {
            It.RemoveCurrent();
            continue;
        }

        // 이전에 구역 안에 있었고 지금은 방 안의 구역 밖이면 시작한다.
        if (!CurrentPlayersInside.Contains(*It))
        {
            if (TryActivateRoom())
            {
                return;
            }
        }
    }
}