#include "WHMonsterPoisonComponent.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "NativeGameplayTags.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Monster/WHMonsterCharacterBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogWHMonsterPoison, Log, All);
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_MonsterPoisonSlow, "SetByCaller.Monster.PoisonSlowMultiplier");

namespace
{
	const FName PoisonDamageName(TEXT("MonsterPoisonDamage"));
	bool HasTag(const UAbilitySystemComponent* ASC, const TCHAR* Name)
	{
		const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(Name), false);
		return Tag.IsValid() && ASC->HasMatchingGameplayTag(Tag);
	}
	bool IsLivingTarget(const UAbilitySystemComponent* ASC, const AActor* Avatar)
	{
		return IsValid(ASC) && IsValid(Avatar) && ASC->GetAvatarActor() == Avatar
			&& ASC->HasAttributeSetForAttribute(UWHCharacterAttributeSet::GetHealthAttribute())
			&& ASC->HasAttributeSetForAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute())
			&& ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute()) > 0.f
			&& !HasTag(ASC, TEXT("State.Debuff.Dead"));
	}
}

UWHMonsterPoisonDamageEffect::UWHMonsterPoisonDamageEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	FGameplayModifierInfo Modifier;
	Modifier.Attribute = UWHCharacterAttributeSet::GetHealthAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	FSetByCallerFloat Magnitude;
	Magnitude.DataName = PoisonDamageName;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Magnitude);
	Modifiers.Add(Modifier);
}

UWHMonsterPoisonSlowEffect::UWHMonsterPoisonSlowEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	FGameplayModifierInfo Modifier;
	Modifier.Attribute = UWHCharacterAttributeSet::GetMoveSpeedAttribute();
	Modifier.ModifierOp = EGameplayModOp::MultiplyCompound;
	FSetByCallerFloat Magnitude;
	Magnitude.DataTag = TAG_MonsterPoisonSlow;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Magnitude);
	Modifiers.Add(Modifier);
}

void UWHMonsterPoisonSubsystem::RemoveSlow(UAbilitySystemComponent* ASC, FWHMonsterPoisonTarget& Target)
{
	const FActiveGameplayEffectHandle Handle = Target.SlowHandle;
	Target.SlowHandle.Invalidate();
	Target.AppliedSlow = 0.f;
	if (IsValid(ASC) && Handle.IsValid()) ASC->RemoveActiveGameplayEffect(Handle);
}

void UWHMonsterPoisonSubsystem::UpdateSlow(UAbilitySystemComponent* ASC, FWHMonsterPoisonTarget& Target)
{
	float Sum = 0.f;
	float Strongest = 0.f;
	for (const auto& Pair : Target.Types)
	{
		const float Slow = Pair.Value.State.Settings.SlowFraction;
		Sum += Slow;
		Strongest = FMath::Max(Strongest, Slow);
	}
	const float Combined = FMath::Clamp(Strongest + (Sum - Strongest) * .5f, 0.f, 1.f);
	if (!IsValid(ASC) || Combined <= 0.f)
	{
		RemoveSlow(ASC, Target);
		return;
	}
	if (Target.SlowHandle.IsValid() && ASC->GetActiveGameplayEffect(Target.SlowHandle))
	{
		if (!FMath::IsNearlyEqual(Target.AppliedSlow, Combined))
			ASC->UpdateActiveGameplayEffectSetByCallerMagnitude(Target.SlowHandle, TAG_MonsterPoisonSlow, 1.f - Combined);
	}
	else
	{
		FGameplayEffectSpec Spec(GetDefault<UWHMonsterPoisonSlowEffect>(), ASC->MakeEffectContext(), 1.f);
		Spec.SetSetByCallerMagnitude(TAG_MonsterPoisonSlow, 1.f - Combined);
		Target.SlowHandle = ASC->ApplyGameplayEffectSpecToSelf(Spec);
	}
	Target.AppliedSlow = Combined;
}

bool UWHMonsterPoisonSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}
TStatId UWHMonsterPoisonSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWHMonsterPoisonSubsystem, STATGROUP_Tickables);
}
void UWHMonsterPoisonSubsystem::Deinitialize()
{
	for (auto& Pair : Poisons) RemoveSlow(Pair.Key.Get(), Pair.Value);
	Poisons.Empty();
	Super::Deinitialize();
}
void UWHMonsterPoisonSubsystem::DealDamage(UAbilitySystemComponent* ASC,
	const FGameplayEffectContextHandle& Context, float Damage)
{
	if (Damage <= 0.f || HasTag(ASC, TEXT("State.Buff.Invulnerable"))) return;
	FGameplayEffectSpec Spec(GetDefault<UWHMonsterPoisonDamageEffect>(), Context, 1.f);
	Spec.SetSetByCallerMagnitude(PoisonDamageName, -Damage);
	// Keep the existing death, replication, dodge, and hit-reaction pipeline.
	ASC->ApplyGameplayEffectSpecToSelf(Spec);
}

void UWHMonsterPoisonSubsystem::AdvanceTarget(UAbilitySystemComponent* ASC,
	FWHMonsterPoisonTarget& Target, double Now)
{
	if (IsLivingTarget(ASC, Target.Avatar.Get()))
	{
		for (auto It = Target.Types.CreateIterator(); It; ++It)
		{
			FWHMonsterPoisonRecord& Record = It.Value();
			while (Record.State.ConsumeTick(Now))
			{
				DealDamage(ASC, Record.Context, Record.State.TickDamage);
				if (!IsLivingTarget(ASC, Target.Avatar.Get())) break;
			}
			if (!IsLivingTarget(ASC, Target.Avatar.Get())) break;
			if (Record.State.HasExpired(Now)) It.RemoveCurrent();
		}
	}
	if (!IsLivingTarget(ASC, Target.Avatar.Get())) Target.Types.Empty();
	UpdateSlow(ASC, Target);
}

void UWHMonsterPoisonSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!GetWorld() || GetWorld()->GetNetMode() == NM_Client) return;
	const double Now = GetWorld()->GetTimeSeconds();
	for (auto It = Poisons.CreateIterator(); It; ++It)
	{
		AdvanceTarget(It.Key().Get(), It.Value(), Now);
		if (It.Value().Types.IsEmpty()) It.RemoveCurrent();
	}
}

bool UWHMonsterPoisonSubsystem::ApplyPoison(AActor* Monster, AActor* Target,
	const FWHMonsterPoisonSettings& Settings, int32 AddedStacks)
{
	if (AddedStacks <= 0 || !Settings.IsValid() || !GetWorld() || GetWorld()->GetNetMode() == NM_Client
		|| !IsValid(Monster) || !Monster->HasAuthority() || !Monster->IsA<AWHMonsterCharacterBase>()) return false;
	const APawn* Pawn = Cast<APawn>(Target);
	UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
	UAbilitySystemComponent* SourceASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Monster);
	if (!Pawn || !Pawn->IsPlayerControlled() || !SourceASC || !IsLivingTarget(ASC, Target)
		|| HasTag(ASC, TEXT("State.Buff.Invulnerable")) || HasTag(ASC, TEXT("State.Dodging"))) return false;

	const double Now = GetWorld()->GetTimeSeconds();
	const TWeakObjectPtr<UAbilitySystemComponent> Key(ASC);
	FWHMonsterPoisonTarget& Active = Poisons.FindOrAdd(Key);
	// PlayerState ASCs may outlive their pawn. Never transfer poison to a new avatar.
	if (Active.Avatar != Target)
	{
		Active.Types.Empty();
		RemoveSlow(ASC, Active);
		Active.Avatar = Target;
	}
	AdvanceTarget(ASC, Active, Now);
	if (!IsLivingTarget(ASC, Target))
	{
		Poisons.Remove(Key);
		return false;
	}
	FGameplayEffectContextHandle Context = SourceASC->MakeEffectContext();
	Context.AddInstigator(Monster, Monster);
	bool bBurst = false;
	float BurstFraction = 0.f;
	if (FWHMonsterPoisonRecord* Existing = Active.Types.Find(Settings.PoisonId))
	{
		// Same kind refreshes without replacing its initial damage/settings snapshot.
		Existing->Context = Context;
		bBurst = Existing->State.Refresh(Now, AddedStacks);
		BurstFraction = Existing->State.Settings.BurstMaxHealthFraction;
	}
	else
	{
		FWHMonsterPoisonRecord Record;
		Record.Context = Context;
		Record.State.Start(Now, ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute()),
			ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute()), Settings, AddedStacks);
		Active.Types.Add(Settings.PoisonId, Record);
		bBurst = Settings.bBurstAtMaxStacks && Record.State.Stacks >= Settings.MaxStacks;
		BurstFraction = Settings.BurstMaxHealthFraction;
	}
	if (bBurst) Active.Types.Remove(Settings.PoisonId);
	UpdateSlow(ASC, Active);
	if (bBurst)
	{
		const float Damage = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute()) * BurstFraction;
		DealDamage(ASC, Context, Damage);
		UE_LOG(LogWHMonsterPoison, Log, TEXT("Poison burst: %s kind=%s damage=%.2f"), *GetNameSafe(Target), *Settings.PoisonId.ToString(), Damage);
		if (!IsLivingTarget(ASC, Target))
		{
			Active.Types.Empty();
			RemoveSlow(ASC, Active);
		}
	}
	if (Active.Types.IsEmpty()) Poisons.Remove(Key);
	return true;
}

int32 UWHMonsterPoisonSubsystem::GetPoisonStacks(AActor* Target, FName PoisonId) const
{
	const UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
	int32 Total = 0;
	for (const auto& Pair : Poisons)
	{
		if (Pair.Key.Get() != ASC || Pair.Value.Avatar != Target) continue;
		for (const auto& Type : Pair.Value.Types)
			if ((PoisonId.IsNone() || Type.Key == PoisonId) && !Type.Value.State.HasExpired(GetWorld()->GetTimeSeconds()))
				Total += Type.Value.State.Stacks;
	}
	return Total;
}

UWHMonsterPoisonComponentBase::UWHMonsterPoisonComponentBase()
{
	PrimaryComponentTick.bCanEverTick = false;
}
FWHMonsterPoisonSettings UWHGoblinShamanPoisonComponent::MakeSettings()
{
	FWHMonsterPoisonSettings Settings;
	Settings.PoisonId = TEXT("GoblinShaman");
	Settings.TickFraction = .04f;
	Settings.bBurstAtMaxStacks = true;
	Settings.BurstMaxHealthFraction = .9f;
	Settings.SlowFraction = .2f;
	return Settings;
}
UWHGoblinShamanPoisonComponent::UWHGoblinShamanPoisonComponent()
{
	Poison = MakeSettings();
}

UWHGoblinShamanEmpoweredPoisonComponent::UWHGoblinShamanEmpoweredPoisonComponent()
{
	StacksPerApplication = 3;
	// The landing skill applies this once to each target in its area.
	bApplyOnProjectileStop = false;
}

bool UWHMonsterPoisonComponentBase::ApplyPoisonToTarget(AActor* Target, AActor* SourceMonster)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return false;
	if (!SourceMonster)
		SourceMonster = GetOwner()->IsA<AWHMonsterCharacterBase>() ? GetOwner() : GetOwner()->GetInstigator();
	if (UWHMonsterPoisonSubsystem* System = GetWorld()->GetSubsystem<UWHMonsterPoisonSubsystem>())
		return System->ApplyPoison(SourceMonster, Target, Poison, StacksPerApplication);
	return false;
}
void UWHMonsterPoisonComponentBase::BeginPlay()
{
	Super::BeginPlay();
	if (bApplyOnProjectileStop && GetOwner()->HasAuthority())
	{
		Movement = GetOwner()->FindComponentByClass<UProjectileMovementComponent>();
		if (Movement)
		{
			// Apply poison before Blueprint direct damage grants hit-react immunity.
			OriginalStopHandlers = Movement->OnProjectileStop;
			Movement->OnProjectileStop.Clear();
			Movement->OnProjectileStop.AddUniqueDynamic(this, &ThisClass::HandleProjectileStop);
		}
	}
}
void UWHMonsterPoisonComponentBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Movement) Movement->OnProjectileStop.RemoveDynamic(this, &ThisClass::HandleProjectileStop);
	Super::EndPlay(EndPlayReason);
}
void UWHMonsterPoisonComponentBase::HandleProjectileStop(const FHitResult& ImpactResult)
{
	if (bImpactHandled || !GetOwner()->HasAuthority()) return;
	bImpactHandled = true;
	const bool bApplied = ApplyPoisonToTarget(ImpactResult.GetActor(), nullptr);
	UE_LOG(LogWHMonsterPoison, Log, TEXT("Poison impact: source=%s target=%s kind=%s applied=%d"),
		*GetNameSafe(GetOwner()->GetInstigator()), *GetNameSafe(ImpactResult.GetActor()), *Poison.PoisonId.ToString(), bApplied);
	OriginalStopHandlers.Broadcast(ImpactResult);
}
