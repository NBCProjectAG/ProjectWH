#include "GridInventoryPickup.h"
#include "GridInventoryComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"

AGridInventoryPickup::AGridInventoryPickup()
{
    bReplicates = true;
    Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
    SetRootComponent(Trigger);
    Trigger->InitSphereRadius(80.f);
    Trigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Trigger->SetCollisionResponseToAllChannels(ECR_Ignore);
    Trigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
    Trigger->SetGenerateOverlapEvents(true);
    Trigger->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::Overlap);
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    Mesh->SetupAttachment(Trigger);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
void AGridInventoryPickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AGridInventoryPickup, DefinitionId);
    DOREPLIFETIME(AGridInventoryPickup, Count);
}
int32 AGridInventoryPickup::TryCollect(APawn* Pawn)
{
    if (!HasAuthority() || bCollecting || Count <= 0 || !IsValid(Pawn) || !Pawn->IsPlayerControlled()
        || !Trigger->IsOverlappingActor(Pawn)) return 0;
    APlayerState* PS = Pawn->GetPlayerState();
    UGridInventoryComponent* Inventory = PS ? PS->FindComponentByClass<UGridInventoryComponent>() : nullptr;
    if (!Inventory) return 0;
    TGuardValue<bool> Guard(bCollecting, true);
    const FGridAddResult Result = Inventory->AddItem(DefinitionId, Count);
    Count = Result.Remaining;
    if (Count == 0) Destroy();
    else if (Result.Added > 0) ForceNetUpdate();
    return Result.Added;
}
void AGridInventoryPickup::Overlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
    TryCollect(Cast<APawn>(OtherActor));
}
