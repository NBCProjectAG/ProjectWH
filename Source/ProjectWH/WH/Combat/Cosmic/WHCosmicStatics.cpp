#include "WHCosmicStatics.h"
#include "WHCosmicCollapse.h"
#include "WHCosmicSettings.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "WH/AbilitySystem/Component/WHAugmentComponent.h"
#include "WH/Boss/WHBossMonsterBase.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Combat/WHCombatStatics.h"
#include "ProjectWH.h"

namespace
{
	const UWHCosmicSettings* Settings()
	{
		return GetDefault<UWHCosmicSettings>();
	}

	TSubclassOf<UGameplayEffect> GetMassEffectClass()
	{
		return GetMutableDefault<UWHCosmicSettings>()->GetMassEffectClass();
	}

	/** Server: when each enemy last collapsed (world time). */
	TMap<TWeakObjectPtr<AActor>, double> LastCollapseTimes;

	bool IsCollapseImmune(AActor* Target)
	{
		const double* LastTime = LastCollapseTimes.Find(Target);
		return LastTime && Target->GetWorld()->GetTimeSeconds() - *LastTime < Settings()->CollapseImmunitySeconds;
	}

	/**
	 * Mass GE stacks don't reach clients (monster ASC = Minimal replication), so mirror the
	 * stack count into a replicated loose tag count for the enemy bar UI.
	 */
	void SetMassTagCount(UAbilitySystemComponent* ASC, int32 Count)
	{
		if (Settings()->MassStackTag.IsValid())
		{
			ASC->SetLooseGameplayTagCount(Settings()->MassStackTag, Count, EGameplayTagReplicationState::TagAndCountToAll);
		}
	}
}

bool FWHCosmicStatics::IsEnemy(const AActor* Instigator, AActor* Target)
{
	if (!Target || Target == Instigator)
	{
		return false;
	}

	UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
	if (!TargetASC || FWHCombatStatics::IsInvulnerable(TargetASC))
	{
		return false;
	}

	const AWHCharacter* InstigatorChar = Cast<AWHCharacter>(Instigator);
	const AWHCharacter* TargetChar = Cast<AWHCharacter>(Target);
	if (InstigatorChar && TargetChar)
	{
		const FGameplayTag InstigatorTeam = InstigatorChar->GetTeamTag();
		const FGameplayTag TargetTeam = TargetChar->GetTeamTag();
		if (InstigatorTeam.IsValid() && TargetTeam.IsValid() && InstigatorTeam.MatchesTagExact(TargetTeam))
		{
			return false;
		}
	}
	return true;
}

void FWHCosmicStatics::GatherEnemiesInRadius(const AActor* Instigator, const UWorld* World, const FVector& Center, float Radius, TArray<AActor*>& OutEnemies)
{
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, Center, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(Radius));
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Actor = Overlap.GetActor();
		if (IsEnemy(Instigator, Actor))
		{
			OutEnemies.AddUnique(Actor);
		}
	}
}

bool FWHCosmicStatics::CanBePulled(const AActor* Target)
{
	const ACharacter* Character = Cast<ACharacter>(Target);
	return Character && Character->GetCharacterMovement() && !Target->IsA<AWHBossMonsterBase>();
}

int32 FWHCosmicStatics::GetMass(AActor* Target)
{
	UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
	const TSubclassOf<UGameplayEffect> MassEffectClass = GetMassEffectClass();
	return TargetASC && MassEffectClass ? TargetASC->GetGameplayEffectCount(MassEffectClass, nullptr) : 0;
}

bool FWHCosmicStatics::AddMass(
	AActor* Instigator,
	AActor* Target,
	int32 Amount,
	TSubclassOf<AWHCosmicCollapse> CollapseClass,
	TSubclassOf<UGameplayEffect> DamageEffectClass,
	const FGameplayTagContainer& SourceAbilityTags,
	bool bCanCollapse)
{
	UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
	UAbilitySystemComponent* SourceASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Instigator);
	if (Amount <= 0 || !TargetASC || !SourceASC || !Target->HasAuthority() || IsCollapseImmune(Target))
	{
		UE_LOG(LogProjectWHGAS, Verbose, TEXT("Cosmic AddMass skipped: %s (Amount=%d TargetASC=%d SourceASC=%d Authority=%d Immune=%d)"), *GetNameSafe(Target), Amount, TargetASC != nullptr, SourceASC != nullptr, Target && Target->HasAuthority(), Target && IsCollapseImmune(Target));
		return false;
	}

	const TSubclassOf<UGameplayEffect> MassEffectClass = GetMassEffectClass();
	if (!MassEffectClass)
	{
		return false;
	}
	const FGameplayEffectSpecHandle Spec = SourceASC->MakeOutgoingSpec(MassEffectClass, 1.0f, SourceASC->MakeEffectContext());
	if (!Spec.IsValid())
	{
		return false;
	}
	const bool bFirstStack = GetMass(Target) == 0;
	FActiveGameplayEffectHandle Handle;
	for (int32 i = 0; i < Amount; ++i)
	{
		Handle = TargetASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	}

	const int32 Mass = GetMass(Target);
	SetMassTagCount(TargetASC, Mass);
	// Stacks expire all at once (ClearEntireStack) or get consumed by a collapse → clear the tag
	if (bFirstStack)
	{
		if (FOnActiveGameplayEffectRemoved_Info* OnRemoved = TargetASC->OnGameplayEffectRemoved_InfoDelegate(Handle))
		{
			OnRemoved->AddLambda([WeakASC = TWeakObjectPtr<UAbilitySystemComponent>(TargetASC)](const FGameplayEffectRemovalInfo&)
			{
				if (UAbilitySystemComponent* ASC = WeakASC.Get())
				{
					SetMassTagCount(ASC, 0);
				}
			});
		}
	}

	const int32 Threshold = GetResonance(Instigator) == EWHCosmicFateType::Pulsar ? Settings()->PulsarResonanceCollapseThreshold : Settings()->CollapseThreshold;
	UE_LOG(LogProjectWHGAS, Verbose, TEXT("Cosmic AddMass: %s +%d -> %d/%d (CanCollapse=%d)"), *GetNameSafe(Target), Amount, Mass, Threshold, bCanCollapse);
	if (!bCanCollapse || Mass < Threshold)
	{
		return false;
	}

	ForceCollapse(Instigator, Target, CollapseClass, DamageEffectClass, SourceAbilityTags);
	return true;
}

void FWHCosmicStatics::ForceCollapse(
	AActor* Instigator,
	AActor* Target,
	TSubclassOf<AWHCosmicCollapse> CollapseClass,
	TSubclassOf<UGameplayEffect> DamageEffectClass,
	const FGameplayTagContainer& SourceAbilityTags)
{
	UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
	if (!TargetASC || !Target->HasAuthority())
	{
		return;
	}
	if (const TSubclassOf<UGameplayEffect> MassEffectClass = GetMassEffectClass())
	{
		TargetASC->RemoveActiveGameplayEffectBySourceEffect(MassEffectClass, nullptr);
	}

	for (auto It = LastCollapseTimes.CreateIterator(); It; ++It)
	{
		if (!It->Key.IsValid())
		{
			It.RemoveCurrent();
		}
	}
	LastCollapseTimes.Add(Target, Target->GetWorld()->GetTimeSeconds());

	SpawnCollapse(Instigator, Target->GetActorLocation(), Target, CollapseClass, DamageEffectClass, SourceAbilityTags);
}

void FWHCosmicStatics::SpawnCollapse(
	AActor* Instigator,
	const FVector& Location,
	AActor* CollapsedTarget,
	TSubclassOf<AWHCosmicCollapse> CollapseClass,
	TSubclassOf<UGameplayEffect> DamageEffectClass,
	const FGameplayTagContainer& SourceAbilityTags)
{
	UWorld* World = Instigator ? Instigator->GetWorld() : nullptr;
	if (!World || !CollapseClass)
	{
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = Instigator;
	SpawnParams.Instigator = Cast<APawn>(Instigator);
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.bDeferConstruction = true;

	if (AWHCosmicCollapse* Collapse = World->SpawnActor<AWHCosmicCollapse>(CollapseClass, Location, FRotator::ZeroRotator, SpawnParams))
	{
		Collapse->Init(CollapsedTarget, DamageEffectClass, SourceAbilityTags);
		Collapse->FinishSpawning(FTransform(Location));
	}
}

EWHCosmicFateType FWHCosmicStatics::GetFate(const AActor* Instigator, bool bSkill1)
{
	const AWHCharacter* Character = Cast<AWHCharacter>(Instigator);
	const UWHAugmentComponent* Augments = Character ? Character->GetAugmentComponent() : nullptr;
	if (!Augments)
	{
		return EWHCosmicFateType::None;
	}

	const TMap<FName, EWHCosmicFateType>& FateNodes = bSkill1 ? Settings()->Skill1FateNodes : Settings()->Skill2FateNodes;
	for (const TPair<FName, EWHCosmicFateType>& Pair : FateNodes)
	{
		if (Augments->HasAppliedNode(Pair.Key))
		{
			return Pair.Value;
		}
	}
	return EWHCosmicFateType::None;
}

EWHCosmicFateType FWHCosmicStatics::GetResonance(const AActor* Instigator)
{
	const EWHCosmicFateType Skill1Fate = GetFate(Instigator, true);
	return Skill1Fate == GetFate(Instigator, false) ? Skill1Fate : EWHCosmicFateType::None;
}

void FWHCosmicStatics::PullToward(AActor* Target, const FVector& Center, float Speed, float DeltaSeconds)
{
	if (!CanBePulled(Target))
	{
		return;
	}

	FVector ToCenter = Center - Target->GetActorLocation();
	ToCenter.Z = 0.0f;
	const float Distance = ToCenter.Size();
	const float StopDistance = Settings()->PullStopDistance;
	if (Distance < StopDistance)
	{
		return;
	}

	const float Step = FMath::Min(Speed * DeltaSeconds, Distance - StopDistance);
	Target->AddActorWorldOffset(ToCenter / Distance * Step, true);
}
