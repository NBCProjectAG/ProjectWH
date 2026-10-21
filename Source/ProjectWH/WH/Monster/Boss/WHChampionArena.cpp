#include "WHChampionArena.h"
#include "Components/BoxComponent.h"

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
