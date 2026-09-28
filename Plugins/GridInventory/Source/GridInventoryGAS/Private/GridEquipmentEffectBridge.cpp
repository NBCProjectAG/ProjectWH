#include "GridEquipmentEffectBridge.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"
#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/Pawn.h"
#include "AbilitySystemGlobals.h"

UGridEquipmentEffectBridge::UGridEquipmentEffectBridge()
{
    PrimaryComponentTick.bCanEverTick = true;
}

void UGridEquipmentEffectBridge::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (!bAutoBindAbilitySystem || !GetOwner() || !GetOwner()->HasAuthority()) return;
    UAbilitySystemComponent* Found = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner(), true);
    if (!Found)
        if (APlayerState* PS = Cast<APlayerState>(GetOwner()))
            Found = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(PS->GetPawn(), true);
    AActor* Avatar = Found ? Found->GetAvatarActor() : nullptr;
    if (Found != ASC.Get() || Avatar != LastAvatar.Get())
    {
        BindAbilitySystemComponent(Found);
        LastAvatar = Avatar;
    }
}

void UGridEquipmentEffectBridge::BeginPlay()
{
    Super::BeginPlay();
    ConnectInventory();
    SyncEquipmentEffects();
}

void UGridEquipmentEffectBridge::ConnectInventory()
{
    if (!GetOwner() || !GetOwner()->HasAuthority()) return;
    UGridInventoryComponent* Found = GetOwner()->FindComponentByClass<UGridInventoryComponent>();
    if (Inventory != Found)
    {
        if (Inventory) Inventory->OnInventoryChanged.RemoveDynamic(this, &ThisClass::SyncEquipmentEffects);
        RemoveOwnedEffects();
        Inventory = Found;
    }
    if (Inventory) Inventory->OnInventoryChanged.AddUniqueDynamic(this, &ThisClass::SyncEquipmentEffects);
}

void UGridEquipmentEffectBridge::BindAbilitySystemComponent(UAbilitySystemComponent* NewASC)
{
    if (!GetOwner() || !GetOwner()->HasAuthority()) return;
    if (ASC.Get() != NewASC)
    {
        if (UAbilitySystemComponent* OldASC = ASC.Get())
            OldASC->OnAnyGameplayEffectRemovedDelegate().Remove(EffectRemovedHandle);
        EffectRemovedHandle.Reset();
        RemoveOwnedEffects(); // Uses the old ASC, before overwriting its reference.
        ASC = NewASC;
        if (NewASC)
            EffectRemovedHandle = NewASC->OnAnyGameplayEffectRemovedDelegate().AddUObject(this, &ThisClass::EffectRemoved);
    }
    if (HasBegunPlay())
    {
        ConnectInventory();
        SyncEquipmentEffects();
    }
}

void UGridEquipmentEffectBridge::UnbindAbilitySystemComponent(UAbilitySystemComponent* DepartingASC)
{
    if (ASC.Get() == DepartingASC) BindAbilitySystemComponent(nullptr);
}

void UGridEquipmentEffectBridge::RemoveOwnedEffects()
{
    // Removal broadcasts callbacks. Clear our bookkeeping before calling into GAS.
    const TMap<FGuid, FActiveGameplayEffectHandle> Previous = MoveTemp(AppliedEffects);
    AppliedEffects.Empty();
    if (UAbilitySystemComponent* Target = ASC.Get())
        for (const auto& Entry : Previous) Target->RemoveActiveGameplayEffect(Entry.Value);
}

void UGridEquipmentEffectBridge::EffectRemoved(const FActiveGameplayEffect& Effect)
{
    for (auto It = AppliedEffects.CreateIterator(); It; ++It)
        if (It.Value() == Effect.Handle) It.RemoveCurrent();
    // No automatic reapplication inside a GAS removal callback. Death/dispel policy belongs to the game.
}

void UGridEquipmentEffectBridge::SetEquipmentEffectsEnabled(bool bEnabled)
{
    if (!GetOwner() || !GetOwner()->HasAuthority()) return;
    bEffectsEnabled = bEnabled;
    if (!bEnabled) RemoveOwnedEffects();
    else SyncEquipmentEffects();
}

void UGridEquipmentEffectBridge::SyncEquipmentEffects()
{
    UAbilitySystemComponent* Target = ASC.Get();
    if (!GetOwner() || !GetOwner()->HasAuthority() || !HasBegunPlay() || !bEffectsEnabled
        || bSynchronizing || !IsValid(Inventory) || !Target || !Target->GetAvatarActor()) return;
    TGuardValue<bool> Guard(bSynchronizing, true);
    TSet<FGuid> Equipped;
    for (const FGridInventorySlot& Slot : Inventory->GetSlotsView())
        if (Slot.EquippedSlot != EGridEquipmentSlot::None && Slot.Item) Equipped.Add(Slot.InstanceId);

    TArray<FActiveGameplayEffectHandle> Removed;
    for (auto It = AppliedEffects.CreateIterator(); It; ++It)
        if (!Equipped.Contains(It.Key())) { Removed.Add(It.Value()); It.RemoveCurrent(); }
    for (const auto& Handle : Removed) Target->RemoveActiveGameplayEffect(Handle);

    for (const FGridInventorySlot& Slot : Inventory->GetSlotsView())
    {
        if (!Equipped.Contains(Slot.InstanceId) || AppliedEffects.Contains(Slot.InstanceId)) continue;
        const auto* EffectClass = EquipmentEffects.Find(Slot.Item->GetDefinitionId());
        if (!EffectClass || !EffectClass->Get()) continue;
        if (EffectClass->Get()->GetDefaultObject<UGameplayEffect>()->DurationPolicy != EGameplayEffectDurationType::Infinite)
        {
            UE_LOG(LogTemp, Warning, TEXT("Equipment effect for %s must be Infinite."), *Slot.Item->GetDefinitionId().ToString());
            continue;
        }
        FGameplayEffectContextHandle Context = Target->MakeEffectContext();
        Context.AddSourceObject(Slot.Item);
        const FGameplayEffectSpecHandle Spec = Target->MakeOutgoingSpec(*EffectClass, 1.f, Context);
        if (!Spec.IsValid()) continue;
        const FActiveGameplayEffectHandle Handle = Target->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
        if (Handle.IsValid() && Target->GetActiveGameplayEffect(Handle)) AppliedEffects.Add(Slot.InstanceId, Handle);
    }
}

void UGridEquipmentEffectBridge::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (Inventory) Inventory->OnInventoryChanged.RemoveDynamic(this, &ThisClass::SyncEquipmentEffects);
    if (UAbilitySystemComponent* Target = ASC.Get()) Target->OnAnyGameplayEffectRemovedDelegate().Remove(EffectRemovedHandle);
    EffectRemovedHandle.Reset();
    RemoveOwnedEffects();
    Inventory = nullptr;
    ASC.Reset();
    Super::EndPlay(EndPlayReason);
}
