#include "WHRoomTrapBase.h"

#include "WHTrapDamageEffect.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/PCG/WHRoomComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/BoxComponent.h"
#include "GameplayEffect.h"
#include "Net/UnrealNetwork.h"

AWHRoomTrapBase::AWHRoomTrapBase()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	EffectBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("EffectBounds"));
	EffectBounds->InitBoxExtent(FVector(150.f, 150.f, 75.f));
	EffectBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	EffectBounds->SetCollisionResponseToAllChannels(ECR_Ignore);
	EffectBounds->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	EffectBounds->SetGenerateOverlapEvents(true);
	RootComponent = EffectBounds;

	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("TrapAbilitySystem"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);
	DamageEffectClass = UWHTrapDamageEffect::StaticClass();
}

UAbilitySystemComponent* AWHRoomTrapBase::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void AWHRoomTrapBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHRoomTrapBase, TrapPhase);
}

void AWHRoomTrapBase::BeginPlay()
{
	Super::BeginPlay();
	AbilitySystemComponent->InitAbilityActorInfo(this, this);
	ReceiveTrapPhaseChanged(TrapPhase);
	if (!HasAuthority())
	{
		return;
	}

	AActor* RoomActor = RoomActorOverride ? RoomActorOverride.Get() : GetParentActor();
	if (!RoomActor)
	{
		RoomActor = GetOwner();
	}
	if (UWHRoomComponent* Room = RoomActor ? RoomActor->FindComponentByClass<UWHRoomComponent>() : nullptr)
	{
		BindToRoom(Room);
	}
}

void AWHRoomTrapBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HasAuthority())
	{
		StopTrap();
	}
	if (UWHRoomComponent* Room = RoomComponent.Get())
	{
		Room->OnRoomStateChanged.RemoveAll(this);
		Room->OnRoomSpawnerGroupSelected.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AWHRoomTrapBase::BindToRoom(UWHRoomComponent* Room)
{
	if (!HasAuthority() || !IsValid(Room) || !Room->GetOwner() || !Room->GetOwner()->HasAuthority())
	{
		return;
	}
	if (UWHRoomComponent* Previous = RoomComponent.Get())
	{
		Previous->OnRoomStateChanged.RemoveAll(this);
		Previous->OnRoomSpawnerGroupSelected.RemoveAll(this);
	}
	StopTrap();
	RoomComponent = Room;
	Room->OnRoomStateChanged.AddUObject(this, &AWHRoomTrapBase::HandleRoomStateChanged);
	Room->OnRoomSpawnerGroupSelected.AddUObject(this, &AWHRoomTrapBase::HandleSpawnerGroupSelected);
	HandleRoomStateChanged(Room);
}

void AWHRoomTrapBase::HandleRoomStateChanged(UWHRoomComponent* Room)
{
	if (Room != RoomComponent.Get())
	{
		return;
	}
	if (Room->GetRoomState() == EWHRoomStateType::Active)
	{
		if (bStartOnRoomStart || (SpawnerGroupNumber > 0 && Room->GetSelectedSpawnerNumber() == SpawnerGroupNumber))
		{
			StartTrap();
		}
	}
	else
	{
		StopTrap();
	}
}

void AWHRoomTrapBase::HandleSpawnerGroupSelected(UWHRoomComponent* Room, int32 SelectedNumber)
{
	if (Room == RoomComponent.Get() && SpawnerGroupNumber > 0 && SelectedNumber == SpawnerGroupNumber)
	{
		StartTrap();
	}
}

void AWHRoomTrapBase::StartTrap()
{
	UWHRoomComponent* Room = RoomComponent.Get();
	if (!HasAuthority() || bRunning || !Room || Room->GetRoomState() != EWHRoomStateType::Active)
	{
		return;
	}
	bRunning = true;
	StartBehavior();
}

void AWHRoomTrapBase::StopTrap()
{
	if (!HasAuthority())
	{
		return;
	}
	if (bRunning)
	{
		bRunning = false;
		StopBehavior();
	}
	SetTrapPhase(EWHTrapPhase::Inactive);
}

void AWHRoomTrapBase::SetTrapPhase(EWHTrapPhase NewPhase)
{
	if (HasAuthority() && TrapPhase != NewPhase)
	{
		TrapPhase = NewPhase;
		ReceiveTrapPhaseChanged(TrapPhase);
		ForceNetUpdate();
	}
}

void AWHRoomTrapBase::OnRep_TrapPhase()
{
	ReceiveTrapPhaseChanged(TrapPhase);
}

bool AWHRoomTrapBase::IsTargetEligible(const AActor* Target) const
{
	if (!HasAuthority() || TrapPhase != EWHTrapPhase::Active || !IsValid(Target))
	{
		return false;
	}
	if (const AWHCharacter* Player = Cast<AWHCharacter>(Target))
	{
		return TargetPolicy != EWHTrapTargetPolicy::MonstersOnly && !Player->IsDead();
	}
	if (const AWHMonsterCharacterBase* Monster = Cast<AWHMonsterCharacterBase>(Target))
	{
		return TargetPolicy != EWHTrapTargetPolicy::PlayersOnly && !Monster->IsDead();
	}
	return false;
}

bool AWHRoomTrapBase::ApplyTrapEffect(AActor* Target)
{
	if (!IsTargetEligible(Target))
	{
		return false;
	}
	UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
	const FGameplayTag DodgeTag = FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"), false);
	if (!TargetASC || FWHCombatStatics::IsInvulnerable(TargetASC)
		|| (DodgeTag.IsValid() && TargetASC->HasMatchingGameplayTag(DodgeTag)))
	{
		return false;
	}

	bool bApplied = false;
	if (DamageEffectClass && DamageAmount > 0.f)
	{
		const FGameplayEffectSpecHandle Spec = AbilitySystemComponent->MakeOutgoingSpec(
			DamageEffectClass, 1.f, AbilitySystemComponent->MakeEffectContext());
		if (Spec.IsValid())
		{
			Spec.Data->SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Trap.Damage")), DamageAmount);
			AbilitySystemComponent->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), TargetASC);
			bApplied = true;
		}
	}
	if (DebuffEffectClass && IsTargetEligible(Target)
		&& FMath::FRand() < FMath::Clamp(DebuffChance, 0.f, 1.f))
	{
		const FGameplayEffectSpecHandle Spec = AbilitySystemComponent->MakeOutgoingSpec(
			DebuffEffectClass, 1.f, AbilitySystemComponent->MakeEffectContext());
		if (Spec.IsValid())
		{
			Spec.Data->SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Trap.DebuffDuration")), DebuffDuration);
			Spec.Data->SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Trap.DebuffMagnitude")), DebuffMagnitude);
			AbilitySystemComponent->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), TargetASC);
			bApplied = true;
		}
	}
	return bApplied;
}

void AWHRoomTrapBase::ApplyToOverlappingTargets()
{
	if (!HasAuthority() || TrapPhase != EWHTrapPhase::Active)
	{
		return;
	}
	TArray<AActor*> Targets;
	EffectBounds->GetOverlappingActors(Targets, APawn::StaticClass());
	for (AActor* Target : Targets)
	{
		ApplyTrapEffect(Target);
	}
}
