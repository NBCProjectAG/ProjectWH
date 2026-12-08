#include "WHMonsterPoisonComponent.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "NativeGameplayTags.h"
#include "GameplayEffectComponents/AssetTagsGameplayEffectComponent.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Combat/WHCombatSettings.h"
#include "WH/Core/WHSettingsAssetUtils.h"
#include "WH/Monster/WHMonsterCharacterBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogWHMonsterPoison, Log, All);
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_MonsterPoisonSlow, "SetByCaller.Monster.PoisonSlowMultiplier");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_MonsterPoisonAttackSlow, "SetByCaller.Monster.PoisonAttackSlowMultiplier");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_StateDebuffPoison, "State.Debuff.Poison");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_DamageTypeDoT, "Damage.Type.DoT");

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

	// 지속 피해: 맞은 쪽이 경직하지 않도록 피해 종류를 표시
	auto* AssetTagsComponent = CreateDefaultSubobject<UAssetTagsGameplayEffectComponent>(TEXT("PoisonDamageTypeTags"));
	GEComponents.Add(AssetTagsComponent);
	FInheritedTagContainer DamageTypeTags;
	DamageTypeTags.AddTag(TAG_DamageTypeDoT);
	AssetTagsComponent->SetAndApplyAssetTagChanges(DamageTypeTags);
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

	// 공속도 GAS 배율로 적용해서 다른 버프와 함께 계산하고, 해제 시 현재 기본 수치로 복구한다.
	FGameplayModifierInfo AttackModifier;
	AttackModifier.Attribute = UWHCharacterAttributeSet::GetAttackSpeedAttribute();
	AttackModifier.ModifierOp = EGameplayModOp::MultiplyCompound;
	FSetByCallerFloat AttackMagnitude;
	AttackMagnitude.DataTag = TAG_MonsterPoisonAttackSlow;
	AttackModifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(AttackMagnitude);
	Modifiers.Add(AttackModifier);

	// 중독 상태 표시 (캐릭터·UI가 읽음). GE가 붙여 주는 태그라 클라에도 복제된다
	auto* TagsComponent = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("PoisonGrantedTags"));
	GEComponents.Add(TagsComponent);
	FInheritedTagContainer GrantedTags;
	GrantedTags.AddTag(TAG_StateDebuffPoison);
	TagsComponent->SetAndApplyTargetTagChanges(GrantedTags);
}

void UWHMonsterPoisonSubsystem::RemoveSlow(UAbilitySystemComponent* ASC, FWHMonsterPoisonTarget& Target)
{
	const FActiveGameplayEffectHandle Handle = Target.SlowHandle;
	Target.SlowHandle.Invalidate();
	Target.AppliedSlow = 0.f;
	Target.AppliedAttackSlow = 0.f;
	if (IsValid(ASC) && Handle.IsValid()) ASC->RemoveActiveGameplayEffect(Handle);
	// 독이 모두 풀릴 때 아이콘도 같이 뗀다
	for (const auto& Pair : Target.Icons)
		if (IsValid(ASC) && Pair.Value.Handle.IsValid()) ASC->RemoveActiveGameplayEffect(Pair.Value.Handle);
	Target.Icons.Empty();
}

void UWHMonsterPoisonSubsystem::SyncIcons(UAbilitySystemComponent* ASC, FWHMonsterPoisonTarget& Target)
{
	// 풀렸거나 중첩·만료 시각이 바뀐 독은 아이콘을 떼고 아래에서 새 값으로 다시 붙인다 (남은 시간 게이지가 처음부터)
	for (auto It = Target.Icons.CreateIterator(); It; ++It)
	{
		const FWHMonsterPoisonRecord* Record = Target.Types.Find(It.Key());
		if (Record && Record->State.Stacks == It.Value().Stacks && Record->State.ExpiresAt == It.Value().ExpiresAt) continue;
		if (IsValid(ASC) && It.Value().Handle.IsValid()) ASC->RemoveActiveGameplayEffect(It.Value().Handle);
		It.RemoveCurrent();
	}
	if (!IsValid(ASC)) return;

	UWHCombatSettings* Settings = GetMutableDefault<UWHCombatSettings>();
	const double Now = GetWorld()->GetTimeSeconds();
	for (const auto& Pair : Target.Types)
	{
		const FWHMonsterPoisonState& State = Pair.Value.State;
		const double Remaining = State.ExpiresAt - Now;
		if (Target.Icons.Contains(Pair.Key) || Remaining <= 0.0) continue;

		TSubclassOf<UGameplayEffect>* EffectClass = Settings->LoadedPoisonStatusEffects.Find(Pair.Key);
		if (!EffectClass)
		{
			const TSoftClassPtr<UGameplayEffect>* Soft = Settings->PoisonStatusEffects.Find(Pair.Key);
			EffectClass = &Settings->LoadedPoisonStatusEffects.Add(Pair.Key, Soft ? WHKeepSettingsAsset(Soft->LoadSynchronous()) : nullptr);
		}
		if (!*EffectClass) continue;

		FGameplayEffectSpec Spec(EffectClass->GetDefaultObject(), ASC->MakeEffectContext(), 1.f);
		Spec.SetDuration(static_cast<float>(Remaining), true);
		Spec.SetStackCount(State.Stacks);
		FWHMonsterPoisonIcon& Icon = Target.Icons.Add(Pair.Key);
		Icon.Handle = ASC->ApplyGameplayEffectSpecToSelf(Spec);
		Icon.Stacks = State.Stacks;
		Icon.ExpiresAt = State.ExpiresAt;
	}
}

void UWHMonsterPoisonSubsystem::UpdateSlow(UAbilitySystemComponent* ASC, FWHMonsterPoisonTarget& Target)
{
	float Sum = 0.f;
	float Strongest = 0.f;
	float AttackSum = 0.f;
	float AttackStrongest = 0.f;
	for (const auto& Pair : Target.Types)
	{
		const float Slow = Pair.Value.State.Settings.SlowFraction;
		Sum += Slow;
		Strongest = FMath::Max(Strongest, Slow);
		const float AttackSlow = Pair.Value.State.Settings.AttackSlowFraction;
		AttackSum += AttackSlow;
		AttackStrongest = FMath::Max(AttackStrongest, AttackSlow);
	}
	// 가장 강한 감속은 전부, 나머지 독은 절반씩 합산. 적용 순서와 무관
	// 예: 30% + 20% 독이면 40% 감속. 같은 ID는 Types에 하나만 있으므로 중복 합산 안 함
	const float Combined = FMath::Clamp(Strongest + (Sum - Strongest) * .5f, 0.f, 1.f);
	// 공속은 최대 90% 감소까지만 허용한다. 공격 자체가 정지하는 것을 막는다.
	const float CombinedAttack = FMath::Clamp(AttackStrongest + (AttackSum - AttackStrongest) * .5f, 0.f, .9f);
	// 감속이 0이어도 중독 중이면 효과를 유지한다 (중독 태그). 독이 하나도 없을 때만 뗀다
	if (!IsValid(ASC) || Target.Types.IsEmpty())
	{
		RemoveSlow(ASC, Target);
		return;
	}
	if (Target.SlowHandle.IsValid() && ASC->GetActiveGameplayEffect(Target.SlowHandle))
	{
		if (!FMath::IsNearlyEqual(Target.AppliedSlow, Combined))
			ASC->UpdateActiveGameplayEffectSetByCallerMagnitude(Target.SlowHandle, TAG_MonsterPoisonSlow, 1.f - Combined);
		if (!FMath::IsNearlyEqual(Target.AppliedAttackSlow, CombinedAttack))
			ASC->UpdateActiveGameplayEffectSetByCallerMagnitude(Target.SlowHandle, TAG_MonsterPoisonAttackSlow, 1.f - CombinedAttack);
	}
	else
	{
		FGameplayEffectSpec Spec(GetDefault<UWHMonsterPoisonSlowEffect>(), ASC->MakeEffectContext(), 1.f);
		Spec.SetSetByCallerMagnitude(TAG_MonsterPoisonSlow, 1.f - Combined);
		Spec.SetSetByCallerMagnitude(TAG_MonsterPoisonAttackSlow, 1.f - CombinedAttack);
		Target.SlowHandle = ASC->ApplyGameplayEffectSpecToSelf(Spec);
	}
	Target.AppliedSlow = Combined;
	Target.AppliedAttackSlow = CombinedAttack;
	SyncIcons(ASC, Target);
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
	// Health를 직접 대입하지 않고 기존 ASC에 효과 전달. 공용 전투 코드 수정 없음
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
			// 늦어진 프레임에서 밀린 피해까지 처리한 뒤 만료 여부 확인
			while (Record.State.ConsumeTick(Now))
			{
				DealDamage(ASC, Record.Context, Record.State.GetTickDamage(
					ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute())));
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
	// PlayerState의 ASC가 남아 있어도 리스폰한 새 캐릭터에 이전 독을 넘기지 않음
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
		// 같은 독이면 최초 피해량과 설정 유지. 마지막 시전자와 중첩/지속 시간만 갱신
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
	// 폭발한 종류만 제거. 다른 독의 지속 피해와 감속은 계속 유지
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
	// 고블린 독 공통 기본값. 기본 투사체와 낙하 스킬이 같은 ID/설정을 사용
	// Duration=5, Interval=1, MaxStacks=10, 최초 현재 체력 기준은 구조체 기본값 사용
	// 다른 독을 C++로 추가할 때는 별도 자식에서 설정을 만들고 고유 ID 지정
	FWHMonsterPoisonSettings Settings;
	Settings.PoisonId = TEXT("GoblinShaman");
	Settings.TickFraction = .04f; // 4%씩 5회 = 최초 현재 체력의 20%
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
	// 범위 판정에서 대상마다 한 번 호출. 투사체 정지 이벤트에는 연결하지 않음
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
			// BP 직접 피해로 피격 무적이 생기기 전에 독부터 적용
			// 기존 정지 이벤트는 보관했다가 HandleProjectileStop 마지막에 다시 호출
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
	// 원래 BP의 직접 피해/이펙트/투사체 제거 처리를 이어서 실행
	OriginalStopHandlers.Broadcast(ImpactResult);
}
