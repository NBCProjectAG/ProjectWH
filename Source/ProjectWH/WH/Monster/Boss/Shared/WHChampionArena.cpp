#include "WHChampionArena.h"
#include "Components/BoxComponent.h"
#include "WH/Monster/Boss/Lich/AI/WHLichCombatAI.h"
#include "WH/PCG/WHRoomComponent.h"

void AWHChampionArena::BeginPlay()
{
    Super::BeginPlay();
    AActor* RoomActor = GetParentActor();
    if (!RoomActor) RoomActor = GetAttachParentActor();
    if (!HasAuthority() || !RoomActor) return;
    OwningRoom = RoomActor->FindComponentByClass<UWHRoomComponent>();
    if (!OwningRoom.IsValid()) return;
    OwningRoom->OnRoomMonsterRegistered.AddUObject(this, &ThisClass::LinkRoomMonster);
    for (AActor* Monster : OwningRoom->GetLivingRoomMonsters()) LinkRoomMonster(Monster);
}

void AWHChampionArena::EndPlay(const EEndPlayReason::Type Reason)
{
    if (OwningRoom.IsValid()) OwningRoom->OnRoomMonsterRegistered.RemoveAll(this);
    Super::EndPlay(Reason);
}

void AWHChampionArena::LinkRoomMonster(AActor* Monster)
{
    if (IsValid(Monster))
        if (auto* Combat = Monster->FindComponentByClass<UWHLichCombatAI>())
            Combat->CombatArena = this;
}

AWHChampionArena::AWHChampionArena()
{
    PrimaryActorTick.bCanEverTick = false;
    Bounds = CreateDefaultSubobject<UBoxComponent>(TEXT("ArenaBounds"));
    SetRootComponent(Bounds);
    Bounds->SetBoxExtent(FVector(1500.f, 1500.f, 500.f));
    Bounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Bounds->SetGenerateOverlapEvents(false);
}

bool AWHChampionArena::ContainsLocation(const FVector& Location) const
{
    const FVector Local = Bounds->GetComponentTransform().InverseTransformPosition(Location);
    const FVector Extent = Bounds->GetUnscaledBoxExtent();
    return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y
        && FMath::Abs(Local.Z) <= Extent.Z;
}
