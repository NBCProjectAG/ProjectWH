#include "WHSacrificeParticipantComponent.h"
#include "WHRoomSacrificeComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "WH/Interaction/WHLootComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"

UWHSacrificeParticipantComponent::UWHSacrificeParticipantComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UWHSacrificeParticipantComponent::Initialize(UWHRoomSacrificeComponent* InRitual)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || Ritual.IsValid() || !InRitual) return;
	Ritual = InRitual;
	// Install the loot gate before binding death. This also blocks auto-loot.
	TInlineComponentArray<UWHLootComponent*> Loots(GetOwner());
	for (UWHLootComponent* Loot : Loots) Loot->SetLootSuppressed(true);
	ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
	const FGameplayTag Dead = FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"), false);
	if (ASC.IsValid() && Dead.IsValid())
	{
		DeadHandle = ASC->RegisterGameplayTagEvent(Dead, EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &ThisClass::OnDeadTag);
		if (ASC->HasMatchingGameplayTag(Dead)) ReportSacrificeEvent();
	}
	GetOwner()->OnDestroyed.AddDynamic(this, &ThisClass::OnOwnerDestroyed);
}

void UWHSacrificeParticipantComponent::OnDeadTag(FGameplayTag Tag, int32 Count)
{
	if (Count > 0) ReportSacrificeEvent();
}

void UWHSacrificeParticipantComponent::ReportSacrificeEvent()
{
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority() || bReported || !Ritual.IsValid()) return;
	// A live monster cannot be offered by calling this Blueprint function early.
	if (const AWHMonsterCharacterBase* Monster = Cast<AWHMonsterCharacterBase>(Owner))
	{
		const FGameplayTag Dead = FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"), false);
		if (!Monster->IsDead() && !(ASC.IsValid() && Dead.IsValid() && ASC->HasMatchingGameplayTag(Dead))) return;
	}
	bReported = true;
	const FVector DeathPosition = Owner->GetActorLocation(); // Before ragdoll moves the body.
	Ritual->HandleParticipantDeath(this, DeathPosition);
	if (Cast<AWHMonsterCharacterBase>(Owner) && !Owner->IsActorBeingDestroyed())
	{
		Owner->SetLifeSpan(FMath::Max(.1f, Ritual->CorpseLifetime));
	}
}

void UWHSacrificeParticipantComponent::OnOwnerDestroyed(AActor* Actor)
{
	// Despawning a live monster is not a sacrifice. Generic registered breakables
	// can report via their normal destruction event without inheriting Monster.
	if (!Cast<AWHMonsterCharacterBase>(Actor)) ReportSacrificeEvent();
}

void UWHSacrificeParticipantComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ASC.IsValid() && DeadHandle.IsValid())
	{
		const FGameplayTag Dead = FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"), false);
		if (Dead.IsValid()) ASC->RegisterGameplayTagEvent(Dead, EGameplayTagEventType::NewOrRemoved).Remove(DeadHandle);
	}
	if (GetOwner()) GetOwner()->OnDestroyed.RemoveDynamic(this, &ThisClass::OnOwnerDestroyed);
	Super::EndPlay(Reason);
}
