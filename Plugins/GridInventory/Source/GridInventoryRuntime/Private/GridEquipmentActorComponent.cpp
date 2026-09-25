#include "GridEquipmentActorComponent.h"
#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/Character.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"

UGridEquipmentActorComponent::UGridEquipmentActorComponent() { PrimaryComponentTick.bCanEverTick = true; }
AActor* UGridEquipmentActorComponent::GetEquipmentActor(FGuid Id) const
{
    const auto* Found = Actors.Find(Id);
    return Found ? Found->Get() : nullptr;
}
void UGridEquipmentActorComponent::RemoveActor(FGuid Id)
{
    TObjectPtr<AActor> Actor;
    if (!Actors.RemoveAndCopyValue(Id, Actor)) return;
    if (IsValid(Actor)) { OnActorUnequipped.Broadcast(Id, Actor); Actor->Destroy(); }
}
void UGridEquipmentActorComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    RefreshEquipmentActors(); // Handles late possession and Pawn replacement without project callbacks.
}
void UGridEquipmentActorComponent::RefreshEquipmentActors()
{
    if (!GetOwner() || !GetOwner()->HasAuthority() || bRefreshing) return;
    TGuardValue<bool> Guard(bRefreshing, true);
    auto* PS = Cast<APlayerState>(GetOwner());
    APawn* Pawn = PS ? PS->GetPawn() : Cast<APawn>(GetOwner());
    Inventory = GetOwner()->FindComponentByClass<UGridInventoryComponent>();
    if (AttachedPawn.Get() != Pawn)
    {
        TArray<FGuid> Ids; Actors.GetKeys(Ids);
        for (FGuid Id : Ids) RemoveActor(Id);
        AttachedPawn = Pawn;
    }
    TSet<FGuid> Equipped;
    if (Inventory && IsValid(Pawn))
        for (const FGridInventorySlot& Slot : Inventory->GetSlotsView())
            if (Slot.Item && Slot.EquippedSlot != EGridEquipmentSlot::None) Equipped.Add(Slot.InstanceId);
    TArray<FGuid> Existing; Actors.GetKeys(Existing);
    for (FGuid Id : Existing) if (!Equipped.Contains(Id) || !IsValid(GetEquipmentActor(Id))) RemoveActor(Id);
    if (!Inventory || !IsValid(Pawn)) return;
    for (const FGridInventorySlot& Slot : Inventory->GetSlotsView())
    {
        if (!Equipped.Contains(Slot.InstanceId) || Actors.Contains(Slot.InstanceId)) continue;
        const auto* Def = EquipmentActors.Find(Slot.Item->GetDefinitionId());
        if (!Def || !Def->ActorClass) continue;
        USkeletalMeshComponent* Mesh = nullptr;
        if (Def->MeshComponentName.IsNone())
        {
            if (auto* Character = Cast<ACharacter>(Pawn)) Mesh = Character->GetMesh();
        }
        else
        {
            TInlineComponentArray<USkeletalMeshComponent*> Meshes(Pawn);
            for (auto* Candidate : Meshes) if (Candidate->GetFName() == Def->MeshComponentName) { Mesh = Candidate; break; }
        }
        if (!Mesh || (!Def->Socket.IsNone() && !Mesh->DoesSocketExist(Def->Socket))) continue;
        AActor* Actor = GetWorld()->SpawnActorDeferred<AActor>(Def->ActorClass, Pawn->GetActorTransform(), Pawn, Pawn,
            ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (!Actor) continue;
        Actor->bOnlyRelevantToOwner = false;
        Actor->bNetUseOwnerRelevancy = true;
        Actor->FinishSpawning(Pawn->GetActorTransform());
        if (IsValid(Actor))
        {
            Actor->SetReplicates(true);
            Actor->SetReplicateMovement(true);
        }
        if (!IsValid(Actor) || !Actor->AttachToComponent(Mesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, Def->Socket))
        {
            if (IsValid(Actor)) Actor->Destroy();
            continue;
        }
        Actors.Add(Slot.InstanceId, Actor);
        OnActorEquipped.Broadcast(Slot.InstanceId, Actor);
    }
}
void UGridEquipmentActorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    TGuardValue<bool> Guard(bRefreshing, true);
    TArray<FGuid> Ids; Actors.GetKeys(Ids);
    for (FGuid Id : Ids) RemoveActor(Id);
    Super::EndPlay(EndPlayReason);
}
