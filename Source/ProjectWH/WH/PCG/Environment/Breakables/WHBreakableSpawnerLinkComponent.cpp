#include "WHBreakableSpawnerLinkComponent.h"

#include "WHBreakableProp.h"
#include "WH/PCG/WHRoomMonsterSpawnerComponent.h"
#include "Components/ChildActorComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

UWHBreakableSpawnerLinkComponent::UWHBreakableSpawnerLinkComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UWHBreakableSpawnerLinkComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	// Room Child Actors are ready after their components have finished BeginPlay.
	BindTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::BindLinks);
}

void UWHBreakableSpawnerLinkComponent::BindLinks()
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	TInlineComponentArray<UChildActorComponent*> Children(GetOwner());
	TInlineComponentArray<UWHRoomMonsterSpawnerComponent*> Spawners(GetOwner());
	for (const FWHBreakableSpawnerLinkStruct& Link : Links)
	{
		UChildActorComponent** Child = Children.FindByPredicate([&](const UChildActorComponent* C) { return C->GetFName() == Link.PropComponentName; });
		AWHBreakableProp* Prop = Child ? Cast<AWHBreakableProp>((*Child)->GetChildActor()) : nullptr;
		if (!IsValid(Prop))
		{
			UE_LOG(LogTemp, Warning, TEXT("[WHBreakableSpawnerLink] %s: missing breakable child %s"), *GetNameSafe(GetOwner()), *Link.PropComponentName.ToString());
			continue;
		}
		auto& Targets = BoundLinks.FindOrAdd(Prop);
		for (const FName Name : Link.SpawnerComponentNames)
		{
			if (auto** Found = Spawners.FindByPredicate([&](const UWHRoomMonsterSpawnerComponent* S) { return S->GetFName() == Name; })) Targets.AddUnique(*Found);
			else UE_LOG(LogTemp, Warning, TEXT("[WHBreakableSpawnerLink] %s: missing spawner %s"), *GetNameSafe(GetOwner()), *Name.ToString());
		}
		Prop->OnBroken.AddUniqueDynamic(this, &ThisClass::HandleBroken);
		Prop->OnDestroyed.AddUniqueDynamic(this, &ThisClass::HandleDestroyed);
		if (Prop->bBroken) StopLinkedSpawners(Prop);
	}
}

void UWHBreakableSpawnerLinkComponent::StopLinkedSpawners(AWHBreakableProp* Prop)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	if (auto* Targets = BoundLinks.Find(Prop)) for (const auto& Target : *Targets) if (auto* Spawner = Target.Get())
	{
		Spawner->StopSpawning();
		// A prop broken before entry must not start spawning when the room later becomes Active.
		Spawner->bSpawnOnRoomStart = false;
		Spawner->bStartByTimedCombatRule = false;
	}
}

void UWHBreakableSpawnerLinkComponent::HandleBroken(AWHBreakableProp* Prop) { StopLinkedSpawners(Prop); }
void UWHBreakableSpawnerLinkComponent::HandleDestroyed(AActor* Prop) { StopLinkedSpawners(Cast<AWHBreakableProp>(Prop)); }

void UWHBreakableSpawnerLinkComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(BindTimer);
	for (const auto& Pair : BoundLinks) if (auto* Prop = Pair.Key.Get())
	{
		Prop->OnBroken.RemoveDynamic(this, &ThisClass::HandleBroken);
		Prop->OnDestroyed.RemoveDynamic(this, &ThisClass::HandleDestroyed);
	}
	BoundLinks.Empty();
	Super::EndPlay(EndPlayReason);
}
