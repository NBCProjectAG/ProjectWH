#include "WHRelicRuntimeComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GameplayEffectExtension.h"
#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerState.h"
#include "GridInventoryComponent.h"
#include "UObject/UnrealType.h"
#include "WH/AbilitySystem/Ability/WHAbility_Dash.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Characters/WHMotionData.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/Item/Components/WHRelicComponent.h"
#include "WH/Item/Effects/WHRelicRuntimeEffects.h"
#include "WH/Item/Actors/WHItemEffectVisualActor.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"
#include "WH/Item/Types/WHRelicRuntimeMath.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/PCG/Orb/WHRoomLightOrb.h"

namespace
{
	FGameplayTag MagnitudeTag() { return FGameplayTag::RequestGameplayTag(TEXT("Data.Item.RuntimeMagnitude")); }
	FGameplayTagContainer AttackTags()
	{
		FGameplayTagContainer Tags;
		for (const TCHAR* Name : {TEXT("Ability.Attack.Basic"), TEXT("Ability.Skill1"), TEXT("Ability.Skill2")})
			Tags.AddTag(FGameplayTag::RequestGameplayTag(Name));
		return Tags;
	}
	bool IsAlive(const UAbilitySystemComponent* ASC)
	{
		return ASC && ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute()) > 0.f;
	}
	bool HasLineOfSight(UWorld* World, const AActor* Source, const AActor* Target)
	{
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(Source);
		Params.AddIgnoredActor(Target);
		return !World->LineTraceTestByChannel(Source->GetActorLocation(), Target->GetActorLocation(), ECC_Visibility, Params);
	}
}

UWHRelicRuntimeComponent::UWHRelicRuntimeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UWHRelicRuntimeComponent::Synchronize(UWHRelicComponent* RelicOwner)
{
	ParentRelics = RelicOwner;
	BindPawn();
	if (!RelicOwner || !OwnerASC.IsValid())
	{
		bPendingSynchronize = RelicOwner && !RelicOwner->GetRelics().IsEmpty();
		SetComponentTickEnabled(RelicOwner && !RelicOwner->GetRelics().IsEmpty());
		return;
	}
	const UGridInventoryComponent* Inventory = GetOwner()->FindComponentByClass<UGridInventoryComponent>();
	if (!Inventory || !Inventory->ItemDefinitions)
	{
		bPendingSynchronize = !RelicOwner->GetRelics().IsEmpty();
		SetComponentTickEnabled(!RelicOwner->GetRelics().IsEmpty());
		return;
	}

	const TArray<FWHRelicEntry> Equipped = RelicOwner->GetRelics();
	bPendingSynchronize = false;
	TSet<FGuid> Present;
	bool bNextMoveBridge = false;
	bool bNextDashOnly = false;
	const bool bPreviousUpdating = bUpdatingModifiers;
	bUpdatingModifiers = true;
	for (const FWHRelicEntry& Entry : Equipped)
	{
		if (!RelicOwner->IsRelicEquipped(Entry.InstanceId) || Entry.RemainingActivations == 0) continue;
		const auto* Row = Inventory->ItemDefinitions->FindRow<FWHItemDefinitionRowStruct>(Entry.DefinitionId, TEXT("RuntimeRelic"));
		if (!Row || !Row->RelicSettings.Runtime.bReplaceOwnedEffects) continue;
		Present.Add(Entry.InstanceId);
		bNextMoveBridge |= Row->RelicSettings.Runtime.KillMoveSpeedPercent > 0.f;
		bNextMoveBridge |= Row->RelicSettings.Runtime.bDashOnly;
		bNextDashOnly |= Row->RelicSettings.Runtime.bDashOnly;
		if (GetOwner()->HasAuthority() && !States.ContainsByPredicate([&Entry](const auto& State) { return State.InstanceId == Entry.InstanceId; }))
		{
			FWHRuntimeRelicState& State = States.AddDefaulted_GetRef();
			State.InstanceId = Entry.InstanceId;
			State.DefinitionId = Entry.DefinitionId;
			State.Settings = Row->RelicSettings.Runtime;
			if (State.Settings.bDashOnly)
				State.OwnedHandles.Add(ApplyEffect(OwnerASC.Get(), UWHRelicDashOnlyStatsEffect::StaticClass(), State.Settings.OtherStatsMultiplier));
			if (!FMath::IsNearlyZero(State.Settings.MaxHealthBonus))
				State.OwnedHandles.Add(ApplyEffect(OwnerASC.Get(), UWHRelicMaxHealthEffect::StaticClass(), State.Settings.MaxHealthBonus));
			if (State.Settings.ProjectileConversionMultiplierPerExtra > 0.f)
			{
				State.ProjectileHandle = ApplyEffect(OwnerASC.Get(), UWHRelicProjectileLimitEffect::StaticClass(), 1.f);
				State.OwnedHandles.Add(State.ProjectileHandle);
			}
		}
	}
	for (int32 Index = States.Num() - 1; Index >= 0; --Index)
	{
		if (!Present.Contains(States[Index].InstanceId))
		{
			RemoveState(States[Index]);
			States.RemoveAt(Index);
		}
	}
	bUpdatingModifiers = bPreviousUpdating;
	if (GetOwner()->HasAuthority())
	{
		UpdateOwnedModifiers();
		if (OwnerASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute()) > OwnerASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute()))
			ApplyEffect(OwnerASC.Get(), UWHRelicHealthEffect::StaticClass(), 0.f);
		UpdateDamageMonitoring();
	}
	// 마지막 이속 유물을 해제한 때도 감소한 MoveSpeed를 실제 이동에 반영합니다.
	UpdateMoveSpeed();
	bNeedsMoveBridge = bNextMoveBridge;
	UpdateMoveSpeed();
	UpdateItemVisuals();
	SetComponentTickEnabled(!Present.IsEmpty() || GetConsumableLifeStealPercent() > 0.f || HasActiveZombieEffect());
	UpdateAttackBlock(bNextDashOnly);
}

void UWHRelicRuntimeComponent::TrackZombieEffect(UAbilitySystemComponent* SourceASC, FActiveGameplayEffectHandle Handle)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !SourceASC || !SourceASC->GetActiveGameplayEffect(Handle)) return;
	Synchronize(GetOwner()->FindComponentByClass<UWHRelicComponent>());
	if (OwnerASC.Get() != SourceASC) return;
	ZombieEffectHandles.Add(Handle);
	SetComponentTickEnabled(true);
	UpdateItemVisuals();
}

bool UWHRelicRuntimeComponent::HasActiveZombieEffect() const
{
	if (!OwnerASC.IsValid()) return false;
	for (const FActiveGameplayEffectHandle Handle : ZombieEffectHandles)
		if (OwnerASC->GetActiveGameplayEffect(Handle)) return true;
	return false;
}

void UWHRelicRuntimeComponent::UpdateItemVisuals()
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !GetWorld()) return;
	for (auto It = ZombieEffectHandles.CreateIterator(); It; ++It)
		if (!OwnerASC.IsValid() || !OwnerASC->GetActiveGameplayEffect(*It)) It.RemoveCurrent();
	FWHItemVisualState Visual;
	Visual.TargetPawn = OwnerASC.IsValid() ? Cast<APawn>(OwnerASC->GetAvatarActor()) : nullptr;
	const bool bAlive = IsValid(Visual.TargetPawn) && IsAlive(OwnerASC.Get());
	const double Now = GetWorld()->GetTimeSeconds();
	if (bAlive)
		for (const auto& State : States)
		{
			if (State.Settings.AuraDefenseReduction > 0.f)
				Visual.DefenseRadius = FMath::Max(Visual.DefenseRadius, State.Settings.AuraRadius);
			if (State.Settings.AuraAttackPowerReductionPercent > 0.f)
				Visual.SuppressionRadius = FMath::Max(Visual.SuppressionRadius, State.Settings.AuraRadius);
			if (State.Settings.AuraDamagePerSecond > 0.f)
				Visual.PlagueRadius = FMath::Max(Visual.PlagueRadius, State.Settings.AuraRadius);
			if (AWHItemEffectVisualActor::AreCharacterAurasVisible()
				&& State.KillStacks > 0 && Now < State.KillExpiresAt)
			{
				Visual.bSealAura |= State.Settings.KillMoveSpeedPercent > 0.f;
				if (State.Settings.KillAttackPowerPerStack > 0.f)
					Visual.GrimoireStacks = FMath::Max(Visual.GrimoireStacks, FMath::Clamp(State.KillStacks, 0, 5));
			}
		}
	if (AWHItemEffectVisualActor::AreCharacterAurasVisible())
	{
		Visual.bZombieAura = bAlive && HasActiveZombieEffect();
		Visual.bPsychoAura = bAlive && GetConsumableLifeStealPercent() > 0.f;
		Visual.PsychoHitAt = Visual.bPsychoAura ? LastPsychoHitAt : -1000.;
		Visual.SealActivatedAt = Visual.bSealAura ? LastSealActivatedAt : -1000.;
	}
	if (Visual.DefenseRadius <= 0.f && Visual.SuppressionRadius <= 0.f && Visual.PlagueRadius <= 0.f
		&& !Visual.bZombieAura && !Visual.bPsychoAura && !Visual.bSealAura && Visual.GrimoireStacks == 0)
	{
		if (IsValid(ItemVisuals)) ItemVisuals->Destroy();
		ItemVisuals = nullptr;
		return;
	}
	if (!IsValid(ItemVisuals))
	{
		FActorSpawnParameters Params;
		Params.Owner = Visual.TargetPawn;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ItemVisuals = GetWorld()->SpawnActor<AWHItemEffectVisualActor>(Visual.TargetPawn->GetActorLocation(), FRotator::ZeroRotator, Params);
	}
	if (IsValid(ItemVisuals)) ItemVisuals->SetVisualState(Visual);
}

void UWHRelicRuntimeComponent::RefreshConsumableLifeSteal()
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	Synchronize(GetOwner()->FindComponentByClass<UWHRelicComponent>());
}

float UWHRelicRuntimeComponent::GetConsumableLifeStealPercent() const
{
	if (!OwnerASC.IsValid()) return 0.f;
	FGameplayEffectQuery Query;
	Query.EffectDefinition = UWHConsumableLifeStealEffect::StaticClass();
	float Percent = 0.f;
	for (const FActiveGameplayEffectHandle Handle : OwnerASC->GetActiveEffects(Query))
	{
		const FActiveGameplayEffect* Effect = OwnerASC->GetActiveGameplayEffect(Handle);
		if (Effect)
			Percent = FMath::Max(Percent, FMath::Clamp(Effect->Spec.GetSetByCallerMagnitude(MagnitudeTag(), false), 0.f, 1.f));
	}
	return Percent;
}

void UWHRelicRuntimeComponent::UpdateDamageMonitoring()
{
	if (!GetWorld() || !GetOwner() || !GetOwner()->HasAuthority()) return;
	const bool bNeedMonitoring = !States.IsEmpty() || GetConsumableLifeStealPercent() > 0.f;
	if (bNeedMonitoring && !SpawnHandle.IsValid())
	{
		SpawnHandle = GetWorld()->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this, &ThisClass::OnActorSpawned));
		for (TActorIterator<AWHMonsterCharacterBase> It(GetWorld()); It; ++It) BindMonster(*It);
	}
	if (!bNeedMonitoring)
	{
		if (SpawnHandle.IsValid()) GetWorld()->RemoveOnActorSpawnedHandler(SpawnHandle);
		SpawnHandle.Reset();
		for (const auto& Pair : HealthListeners)
			if (Pair.Key.IsValid()) Pair.Key->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetHealthAttribute()).Remove(Pair.Value);
		HealthListeners.Reset();
		PendingMonsters.Reset();
		PendingDamage.Reset();
	}
}

void UWHRelicRuntimeComponent::UpdateAttackBlock(bool bDashOnly)
{
	if (!OwnerASC.IsValid() || bAttackAbilitiesBlocked == bDashOnly) return;
	const FGameplayTagContainer Tags = AttackTags();
	if (bDashOnly)
	{
		OwnerASC->BlockAbilitiesWithTags(Tags);
		OwnerASC->CancelAbilities(&Tags);
	}
	else OwnerASC->UnBlockAbilitiesWithTags(Tags);
	bAttackAbilitiesBlocked = bDashOnly;
}

void UWHRelicRuntimeComponent::BindPawn()
{
	const APlayerState* PS = Cast<APlayerState>(GetOwner());
	UAbilitySystemComponent* NewASC = PS ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(PS->GetPawn()) : nullptr;
	// OnPawnSet이 캐릭터의 ASC 초기화보다 먼저 발생할 수 있습니다. 다음 틱에서 다시 연결합니다.
	if (NewASC && (!NewASC->GetAvatarActor() || !NewASC->HasAttributeSetForAttribute(UWHCharacterAttributeSet::GetHealthAttribute()))) NewASC = nullptr;
	if (OwnerASC.Get() == NewASC) return;
	ResetRuntime();
	OwnerASC = NewASC;
	if (!NewASC) return;
	MoveSpeedHandle = NewASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetMoveSpeedAttribute()).AddUObject(this, &ThisClass::OnMoveSpeedChanged);
	ProjectileChangedHandle = NewASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetProjectileCountAttribute()).AddUObject(this, &ThisClass::OnProjectileCountChanged);
	PreviousLocation = NewASC->GetAvatarActor()->GetActorLocation();
}

void UWHRelicRuntimeComponent::ResetRuntime()
{
	TGuardValue<bool> Guard(bUpdatingModifiers, true);
	if (IsValid(ItemVisuals) && GetOwner() && GetOwner()->HasAuthority()) ItemVisuals->Destroy();
	ItemVisuals = nullptr;
	ZombieEffectHandles.Reset();
	LastPsychoHitAt = LastSealActivatedAt = -1000.;
	for (auto& State : States) RemoveState(State);
	UpdateAttackBlock(false);
	States.Reset();
	if (OwnerASC.IsValid())
	{
		OwnerASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetMoveSpeedAttribute()).Remove(MoveSpeedHandle);
		OwnerASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetProjectileCountAttribute()).Remove(ProjectileChangedHandle);
	}
	for (const auto& Pair : HealthListeners)
		if (Pair.Key.IsValid()) Pair.Key->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetHealthAttribute()).Remove(Pair.Value);
	HealthListeners.Reset();
	if (SpawnHandle.IsValid() && GetWorld()) GetWorld()->RemoveOnActorSpawnedHandler(SpawnHandle);
	SpawnHandle.Reset();
	MoveSpeedHandle.Reset();
	ProjectileChangedHandle.Reset();
	OwnerASC.Reset();
	PendingMonsters.Reset();
	PendingDamage.Reset();
	DashHits.Reset();
	LastDashMontage.Reset();
	bWasDashContactPhase = false;
	bNeedsMoveBridge = false;
}

void UWHRelicRuntimeComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	ResetRuntime();
	Super::EndPlay(Reason);
}

void UWHRelicRuntimeComponent::RemoveState(FWHRuntimeRelicState& State)
{
	if (OwnerASC.IsValid())
	{
		for (auto Handle : State.OwnedHandles) OwnerASC->RemoveActiveGameplayEffect(Handle);
		for (auto Handle : {State.AttackHandle, State.DefenseHandle, State.MultiplierHandle, State.MoveHandle})
			if (Handle.IsValid()) OwnerASC->RemoveActiveGameplayEffect(Handle);
	}
	for (const auto& Pair : State.AuraTargets)
		if (Pair.Key.IsValid()) for (auto Handle : Pair.Value.Effects) Pair.Key->RemoveActiveGameplayEffect(Handle);
	State.AuraTargets.Reset();
}

FActiveGameplayEffectHandle UWHRelicRuntimeComponent::ApplyEffect(UAbilitySystemComponent* Target,
	TSubclassOf<UGameplayEffect> EffectClass, float Magnitude, FGameplayTag AssetTag)
{
	if (!Target || !OwnerASC.IsValid() || !GetOwner()->HasAuthority()) return FActiveGameplayEffectHandle();
	auto Context = OwnerASC->MakeEffectContext();
	Context.AddSourceObject(this);
	auto Spec = OwnerASC->MakeOutgoingSpec(EffectClass, 1.f, Context);
	if (!Spec.IsValid()) return FActiveGameplayEffectHandle();
	Spec.Data->SetSetByCallerMagnitude(MagnitudeTag(), Magnitude);
	if (AssetTag.IsValid()) Spec.Data->AddDynamicAssetTag(AssetTag);
	return Target->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
}

void UWHRelicRuntimeComponent::SetModifier(FActiveGameplayEffectHandle& Handle,
	TSubclassOf<UGameplayEffect> EffectClass, float Magnitude)
{
	if (!OwnerASC.IsValid()) return;
	if (Handle.IsValid() && OwnerASC->GetActiveGameplayEffect(Handle))
	{
		const auto* Existing = OwnerASC->GetActiveGameplayEffect(Handle);
		const float Previous = Existing->Spec.GetSetByCallerMagnitude(MagnitudeTag(), false);
		if (!FMath::IsNearlyEqual(Previous, Magnitude)) OwnerASC->UpdateActiveGameplayEffectSetByCallerMagnitude(Handle, MagnitudeTag(), Magnitude);
	}
	else Handle = ApplyEffect(OwnerASC.Get(), EffectClass, Magnitude);
}

void UWHRelicRuntimeComponent::UpdateOwnedModifiers()
{
	if (bUpdatingModifiers || !OwnerASC.IsValid() || !GetOwner()->HasAuthority()) return;
	TGuardValue<bool> Guard(bUpdatingModifiers, true);
	TArray<FActiveGameplayEffectHandle> Limits;
	for (const auto& State : States) if (State.ProjectileHandle.IsValid()) Limits.Add(State.ProjectileHandle);
	FGameplayTagContainer OwnedTags;
	OwnerASC->GetOwnedGameplayTags(OwnedTags);
	const float UnrestrictedCount = OwnerASC->GetFilteredAttributeValue(UWHCharacterAttributeSet::GetProjectileCountAttribute(), FGameplayTagRequirements(), OwnedTags, Limits);
	const double Now = GetWorld()->GetTimeSeconds();
	for (auto& State : States)
	{
		const auto& Settings = State.Settings;
		if (State.KillStacks > 0 && Now >= State.KillExpiresAt) State.KillStacks = 0;
		SetModifier(State.AttackHandle, UWHRelicAttackEffect::StaticClass(), Settings.AttackPowerBonus + State.KillStacks * Settings.KillAttackPowerPerStack);
		const bool bCondition = Settings.ConditionalDefenseTag.IsValid() && OwnedTags.HasTag(Settings.ConditionalDefenseTag);
		SetModifier(State.DefenseHandle, UWHRelicDefenseEffect::StaticClass(), Settings.DefenseBonus + State.KillStacks * Settings.KillDefensePerStack + (bCondition ? Settings.ConditionalDefenseBonus : 0.f));
		SetModifier(State.MultiplierHandle, UWHRelicAttackMultiplierEffect::StaticClass(), WHRelicRuntimeMath::ConversionMultiplier(Settings.AttackPowerMultiplier, Settings.ProjectileConversionMultiplierPerExtra, UnrestrictedCount));
		if (Settings.KillMoveSpeedPercent > 0.f)
			SetModifier(State.MoveHandle, UWHRelicMoveSpeedEffect::StaticClass(), 1.f + (State.KillStacks > 0 ? Settings.KillMoveSpeedPercent : 0.f));
	}
}

void UWHRelicRuntimeComponent::OnActorSpawned(AActor* Actor)
{
	if (Cast<AWHMonsterCharacterBase>(Actor)) PendingMonsters.Add(Actor);
}

void UWHRelicRuntimeComponent::BindMonster(AActor* Actor)
{
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor);
	if (!ASC || !ASC->HasAttributeSetForAttribute(UWHCharacterAttributeSet::GetHealthAttribute())) return;
	if (!HealthListeners.Contains(ASC))
		HealthListeners.Add(ASC, ASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetHealthAttribute()).AddUObject(this, &ThisClass::OnMonsterHealthChanged, TWeakObjectPtr<AActor>(Actor)));
}

void UWHRelicRuntimeComponent::OnMonsterHealthChanged(const FOnAttributeChangeData& Data, TWeakObjectPtr<AActor> Target)
{
	if (!Data.GEModData || !OwnerASC.IsValid() || !GetOwner()->HasAuthority()) return;
	if (Data.GEModData->EffectSpec.GetContext().GetOriginalInstigatorAbilitySystemComponent() != OwnerASC.Get()) return;
	const float Damage = WHRelicRuntimeMath::ActualDamage(Data.OldValue, Data.NewValue);
	if (Damage <= 0.f) return;
	// 원래 GE의 후처리가 끝난 다음 처리합니다. 콜백 안에서 같은 ASC를 다시 변경하지 않습니다.
	float ConsumablePercent = GetConsumableLifeStealPercent();
	FGameplayTagContainer AssetTags;
	Data.GEModData->EffectSpec.GetAllAssetTags(AssetTags);
	// Passive relic damage must not turn the consumable into an aura/dash effect.
	for (const TCHAR* TagName : {TEXT("Item.Runtime.AuraDamage"), TEXT("Item.Runtime.DashDamage"), TEXT("Item.Runtime.Recoil")})
		if (AssetTags.HasTag(FGameplayTag::RequestGameplayTag(TagName))) ConsumablePercent = 0.f;
	PendingDamage.Add({Target, Damage, Data.OldValue > 0.f && Data.NewValue <= 0.f, ConsumablePercent});
}

void UWHRelicRuntimeComponent::ProcessDamageEvents()
{
	TArray<FWHRuntimeDamageEvent> Events = MoveTemp(PendingDamage);
	PendingDamage.Reset();
	if (!IsAlive(OwnerASC.Get())) return;
	for (const auto& Event : Events)
	{
		const float ConsumableHeal = Event.Damage * Event.ConsumableLifeStealPercent;
		if (ConsumableHeal > 0.f) LastPsychoHitAt = GetWorld()->GetTimeSeconds();
		float Heal = ConsumableHeal;
		for (auto& State : States)
		{
			Heal += Event.Damage * FMath::Max(0.f, State.Settings.LifeStealPercent);
			if (Event.bKilled && (State.Settings.KillAttackPowerPerStack > 0.f || State.Settings.KillDefensePerStack > 0.f || State.Settings.KillMoveSpeedPercent > 0.f))
			{
				if (State.Settings.KillMoveSpeedPercent > 0.f
					&& (State.KillStacks <= 0 || GetWorld()->GetTimeSeconds() >= State.KillExpiresAt))
					LastSealActivatedAt = GetWorld()->GetTimeSeconds();
				State.KillStacks = WHRelicRuntimeMath::AddKillStack(State.KillStacks, State.Settings.MaxKillStacks);
				State.KillExpiresAt = GetWorld()->GetTimeSeconds() + FMath::Max(0.f, State.Settings.KillBuffDuration);
				UE_LOG(LogTemp, Log, TEXT("[WHRelicRuntime] Kill Item=%s Stacks=%d Duration=%.1f"), *State.DefinitionId.ToString(), State.KillStacks, State.Settings.KillBuffDuration);
			}
		}
		if (Heal > 0.f)
		{
			ApplyEffect(OwnerASC.Get(), UWHRelicHealthEffect::StaticClass(), Heal);
			UE_LOG(LogTemp, Log, TEXT("[WHRelicRuntime] LifeSteal Damage=%.2f RequestedHeal=%.2f"), Event.Damage, Heal);
			if (ConsumableHeal > 0.f)
				UE_LOG(LogTemp, Log, TEXT("[WHConsumableRuntime] LifeSteal Damage=%.2f Percent=%.2f RequestedHeal=%.2f"), Event.Damage, Event.ConsumableLifeStealPercent, ConsumableHeal);
		}
	}
}

void UWHRelicRuntimeComponent::UpdateAuras()
{
	AActor* Pawn = OwnerASC->GetAvatarActor();
	for (auto& State : States)
	{
		const auto& Settings = State.Settings;
		if (Settings.AuraRadius <= 0.f) continue;
		TSet<TWeakObjectPtr<UAbilitySystemComponent>> InRange;
		if (IsAlive(OwnerASC.Get()))
		{
			TArray<FOverlapResult> Overlaps;
			FCollisionQueryParams Params;
			Params.AddIgnoredActor(Pawn);
			GetWorld()->OverlapMultiByObjectType(Overlaps, Pawn->GetActorLocation(), FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(Settings.AuraRadius), Params);
			for (const auto& Overlap : Overlaps)
			{
				auto* Monster = Cast<AWHMonsterCharacterBase>(Overlap.GetActor());
				if (!Monster || Monster->IsDead() || !HasLineOfSight(GetWorld(), Pawn, Monster)) continue;
				auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Monster);
				if (!IsAlive(ASC) || InRange.Contains(ASC)) continue;
				InRange.Add(ASC);
				if (State.AuraTargets.Contains(ASC)) continue;
				auto& Handles = State.AuraTargets.Add(ASC).Effects;
				if (Settings.AuraAttackPowerReductionPercent > 0.f)
					Handles.Add(ApplyEffect(ASC, UWHRelicAttackMultiplierEffect::StaticClass(), 1.f - FMath::Clamp(Settings.AuraAttackPowerReductionPercent, 0.f, 1.f)));
				if (Settings.AuraDefenseReduction > 0.f)
					Handles.Add(ApplyEffect(ASC, UWHRelicDefenseEffect::StaticClass(), -Settings.AuraDefenseReduction));
				if (Settings.AuraDamagePerSecond > 0.f)
					Handles.Add(ApplyEffect(ASC, UWHRelicAuraDamageEffect::StaticClass(), -Settings.AuraDamagePerSecond, FGameplayTag::RequestGameplayTag(TEXT("Item.Runtime.AuraDamage"))));
			}
		}
		for (auto It = State.AuraTargets.CreateIterator(); It; ++It)
		{
			if (!InRange.Contains(It.Key()))
			{
				if (It.Key().IsValid()) for (auto Handle : It.Value().Effects) It.Key()->RemoveActiveGameplayEffect(Handle);
				It.RemoveCurrent();
			}
		}
	}
}

void UWHRelicRuntimeComponent::UpdateDashContacts()
{
	AActor* Pawn = OwnerASC->GetAvatarActor();
	const FVector CurrentLocation = Pawn->GetActorLocation();
	UAnimMontage* Montage = OwnerASC->GetCurrentMontage();
	bool bContactPhase = false, bBeginMontage = false;
	for (const FGameplayAbilitySpec& Spec : OwnerASC->GetActivatableAbilities())
	{
		if (!Spec.IsActive()) continue;
		const auto* Dash = Cast<UWHAbility_Dash>(Spec.GetPrimaryInstance());
		if (!Dash) continue;
		// 공개 GAS 정보와 기존 반사 프로퍼티를 읽습니다. 원래 대시 구현은 수정하지 않습니다.
		const auto* BeginProperty = FindFProperty<FObjectPropertyBase>(Dash->GetClass(), TEXT("DashBeginMontage"));
		// 대쉬 몽타주는 영웅마다 다르므로 GA가 아니라 캐릭터의 MotionData에 있다
		const AWHCharacter* DashCharacter = Cast<AWHCharacter>(Pawn);
		const UWHMotionData* Motion = DashCharacter ? DashCharacter->GetMotionData() : nullptr;
		bBeginMontage = Montage && BeginProperty && BeginProperty->GetObjectPropertyValue_InContainer(Dash) == Montage;
		bContactPhase = bBeginMontage || (Montage && Motion && Motion->DashLoopMontage == Montage);
		break;
	}
	if (bContactPhase && (!bWasDashContactPhase || (bBeginMontage && Montage != LastDashMontage.Get()))) DashHits.Reset();
	if (bContactPhase && IsAlive(OwnerASC.Get()))
	{
		float Multiplier = 0.f, RecoilPercent = 0.f;
		for (const auto& State : States)
		{
			Multiplier += FMath::Max(0.f, State.Settings.DashDamageMultiplier);
			RecoilPercent = FMath::Max(RecoilPercent, State.Settings.DashRecoilPercent);
		}
		if (Multiplier > 0.f)
{
    TArray<FHitResult> Hits;

    FCollisionQueryParams Params;
    Params.AddIgnoredActor(Pawn);

    const ACharacter* Character = Cast<ACharacter>(Pawn);

    const UCapsuleComponent* Capsule =
        Character ? Character->GetCapsuleComponent() : nullptr;

    const float Radius =
        Capsule ? Capsule->GetScaledCapsuleRadius() : 40.f;

    const float HalfHeight =
        Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 88.f;

    // 기존 몬스터와 일반적인 기믹 피격 컴포넌트를 검색한다.
    FCollisionObjectQueryParams ObjectParams;
    ObjectParams.AddObjectTypesToQuery(ECC_Pawn);
    ObjectParams.AddObjectTypesToQuery(ECC_WorldDynamic);
    ObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);

    GetWorld()->SweepMultiByObjectType(
        Hits,
        PreviousLocation,
        CurrentLocation,
        FQuat::Identity,
        ObjectParams,
        FCollisionShape::MakeCapsule(Radius, HalfHeight),
        Params);

    const FGameplayAttribute HealthAttribute =
        UWHCharacterAttributeSet::GetHealthAttribute();

    const FGameplayAttribute DefenseAttribute =
        UWHCharacterAttributeSet::GetDefenseAttribute();

    const FGameplayAttribute AttackAttribute =
        UWHCharacterAttributeSet::GetAttackPowerAttribute();

    const FName DamageableGimmickTag(TEXT("DamageableGimmick"));

    for (const FHitResult& Hit : Hits)
    {
        if (!IsAlive(OwnerASC.Get()))
        {
            break;
        }

        AActor* Candidate = Hit.GetActor();

        if (!IsValid(Candidate)
            || Candidate == Pawn
            || Candidate->IsActorBeingDestroyed()
            || DashHits.Contains(Candidate))
        {
            continue;
        }

        AWHMonsterCharacterBase* Monster =
            Cast<AWHMonsterCharacterBase>(Candidate);

        AWHRoomLightOrb* Orb =
            Cast<AWHRoomLightOrb>(Candidate);

        if (Monster)
        {
            if (Monster->IsDead())
            {
                continue;
            }
        }
        else
        {
            // 플레이어 등 몬스터가 아닌 Pawn은 피해 대상에서 제외한다.
            if (Candidate->IsA<APawn>())
            {
                continue;
            }

            // 구슬 또는 명시적으로 허용한 기믹만 추가 대상으로 받는다.
            if (!Orb
                && !Candidate->ActorHasTag(DamageableGimmickTag))
            {
                continue;
            }
        }

        UAbilitySystemComponent* Target =
            UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(
                Candidate);

        if (!IsValid(Target)
            || !Target->HasAttributeSetForAttribute(HealthAttribute)
            || Target->GetNumericAttribute(HealthAttribute) <= 0.f
            || FWHCombatStatics::IsInvulnerable(Target))
        {
            continue;
        }

        // 움직이는 구슬은 고정된 액터 기준점 대신 실제 구슬 위치를 쓴다.
        const FVector TargetLocation = Orb
            ? Orb->GetOrbWorldLocation()
            : Candidate->GetActorLocation();

        FCollisionQueryParams SightParams;
        SightParams.AddIgnoredActor(Pawn);
        SightParams.AddIgnoredActor(Candidate);

        if (GetWorld()->LineTraceTestByChannel(
                Pawn->GetActorLocation(),
                TargetLocation,
                ECC_Visibility,
                SightParams))
        {
            continue;
        }

        // Defense Attribute가 없는 기믹은 방어력 0으로 처리한다.
        const float Defense =
            Target->HasAttributeSetForAttribute(DefenseAttribute)
                ? Target->GetNumericAttribute(DefenseAttribute)
                : 0.f;

        const float Damage = FMath::Max(
            0.f,
            OwnerASC->GetNumericAttribute(AttackAttribute)
                * Multiplier
                - Defense);

        if (Damage <= 0.f)
        {
            continue;
        }

        const float Before =
            Target->GetNumericAttribute(HealthAttribute);

        // 효과 적용 중 재진입하더라도 한 대시에서 중복 타격하지 않는다.
        DashHits.Add(Candidate);

        const TWeakObjectPtr<UAbilitySystemComponent> WeakTarget(Target);
        const FString TargetName = GetNameSafe(Candidate);

        ApplyEffect(
            Target,
            UWHRelicHealthEffect::StaticClass(),
            -Damage,
            FGameplayTag::RequestGameplayTag(
                TEXT("Item.Runtime.DashDamage")));

        // 피해 적용으로 대상이 파괴될 수 있으므로 ASC를 다시 확인한다.
        UAbilitySystemComponent* RemainingTarget = WeakTarget.Get();

        float Actual = 0.f;

        if (IsValid(RemainingTarget)
            && RemainingTarget->HasAttributeSetForAttribute(
                HealthAttribute))
        {
            Actual = WHRelicRuntimeMath::ActualDamage(
                Before,
                RemainingTarget->GetNumericAttribute(HealthAttribute));
        }

        const float Recoil =
            Actual * FMath::Max(0.f, RecoilPercent);

        if (Recoil > 0.f && IsAlive(OwnerASC.Get()))
        {
            ApplyEffect(
                OwnerASC.Get(),
                UWHRelicHealthEffect::StaticClass(),
                -Recoil,
                FGameplayTag::RequestGameplayTag(
                    TEXT("Item.Runtime.Recoil")));
        }

        UE_LOG(
            LogTemp,
            Log,
            TEXT("[WHRelicRuntime] Dash Target=%s Damage=%.2f Recoil=%.2f"),
            *TargetName,
            Actual,
            Recoil);
			}
		}
	}
	PreviousLocation = CurrentLocation;
	bWasDashContactPhase = bContactPhase;
	LastDashMontage = Montage;
}

void UWHRelicRuntimeComponent::UpdateMoveSpeed()
{
	if (!bNeedsMoveBridge || !OwnerASC.IsValid()) return;
	if (ACharacter* Character = Cast<ACharacter>(OwnerASC->GetAvatarActor()))
		Character->GetCharacterMovement()->MaxWalkSpeed = FMath::Max(0.f, OwnerASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMoveSpeedAttribute()));
}
void UWHRelicRuntimeComponent::OnMoveSpeedChanged(const FOnAttributeChangeData& Data) { UpdateMoveSpeed(); }
void UWHRelicRuntimeComponent::OnProjectileCountChanged(const FOnAttributeChangeData& Data) { UpdateOwnedModifiers(); }

void UWHRelicRuntimeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const APlayerState* PS = Cast<APlayerState>(GetOwner());
	const auto* PawnASC = PS ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(PS->GetPawn()) : nullptr;
	if (PawnASC != OwnerASC.Get() || bPendingSynchronize) Synchronize(ParentRelics.Get());
	if (!OwnerASC.IsValid()) { UpdateItemVisuals(); return; }
	UpdateMoveSpeed();
	if (!GetOwner()->HasAuthority()) return;
	for (int32 Index = PendingMonsters.Num() - 1; Index >= 0; --Index)
	{
		if (!PendingMonsters[Index].IsValid()) { PendingMonsters.RemoveAtSwap(Index); continue; }
		BindMonster(PendingMonsters[Index].Get());
		const auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(PendingMonsters[Index].Get());
		if (ASC && HealthListeners.Contains(ASC)) PendingMonsters.RemoveAtSwap(Index);
	}
	ProcessDamageEvents();
	UpdateDamageMonitoring();
	UpdateItemVisuals();
	if (States.IsEmpty() && GetConsumableLifeStealPercent() <= 0.f && !HasActiveZombieEffect() && !bPendingSynchronize)
	{
		SetComponentTickEnabled(false);
		return;
	}
	UpdateOwnedModifiers();
	UpdateDashContacts();
	if (GetWorld()->GetTimeSeconds() >= NextAuraUpdate)
	{
		NextAuraUpdate = GetWorld()->GetTimeSeconds() + 0.2;
		UpdateAuras();
		for (auto It = HealthListeners.CreateIterator(); It; ++It) if (!It.Key().IsValid()) It.RemoveCurrent();
	}
}
