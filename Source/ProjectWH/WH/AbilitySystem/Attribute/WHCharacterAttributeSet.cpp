#include "WHCharacterAttributeSet.h"
#include "Components/StaticMeshComponent.h"
#include "Net/UnrealNetwork.h"
#include "GameplayEffectExtension.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Combat/WHCombatMessageTypes.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Core/WHPlayerController.h"
#include "WH/Core/WHPlayerState.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Monster/Boss/Lich/AI/WHLichCombatAI.h"
#include "WH/PCG/Environment/Breakables/WHBreakableProp.h"
#include "WH/PCG/RoomTraps/WHRoomTrapBase.h"

UWHCharacterAttributeSet::UWHCharacterAttributeSet()
{
	// 밸런스 숫자(체력·공격력·이동 속도 등)는 여기 두지 않는다. 각자 표나 자기 코드에서 넣는다
	// (영웅 DT_WHHeroStats → AWHCharacter::InitializeHeroStats, 몬스터 DT_WHMonsterStats, 보스·방 구슬은 자기 초기화).
	// 곱해서 쓰는 값만 "효과 없음"인 1로 둔다 — 0이면 버프 배율이나 피해 계산이 0이 된다. 나머지는 기본 0.
	AttackSpeed.SetBaseValue(1.f);
	AttackSpeed.SetCurrentValue(1.f);
	ProjectileCount.SetBaseValue(1.f);
	ProjectileCount.SetCurrentValue(1.f);

	Skill1Coefficient.SetBaseValue(1.f);
	Skill1Coefficient.SetCurrentValue(1.f);
	Skill2Coefficient.SetBaseValue(1.f);
	Skill2Coefficient.SetCurrentValue(1.f);

	CriticalDamage.SetBaseValue(1.f);
	CriticalDamage.SetCurrentValue(1.f);
	DamageTakenMultiplier.SetBaseValue(1.f);
	DamageTakenMultiplier.SetCurrentValue(1.f);
}

void UWHCharacterAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, Health, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, MaxHealth, COND_None, REPNOTIFY_Always);

	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, Mana, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, MaxMana, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, AttackPower, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, Defense, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, AttackSpeed, COND_OwnerOnly, REPNOTIFY_Always);
	// 다른 플레이어 화면도 MaxWalkSpeed를 맞춰야 애니(속도 ÷ MaxWalkSpeed로 걷기/질주 판단)가 맞으므로 모두에게
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, MoveSpeed, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, CriticalChance, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, ProjectileCount, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, ProjectileBonusCount, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, SkillCooldownReductionPercent, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, Skill1Coefficient, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, Skill2Coefficient, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, CriticalDamage, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, DamageIncrease, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, BasicAttackDamageIncrease, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, Skill1DamageIncrease, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, Skill2DamageIncrease, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, EliteDamageIncrease, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, BossDamageIncrease, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, DamageReduction, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWHCharacterAttributeSet, DamageTakenMultiplier, COND_OwnerOnly, REPNOTIFY_Always);
}

namespace
{
float ProtectLastStandHealth(const UWHCharacterAttributeSet& Stats, float Value)
{
    if (Value > Stats.GetMaxHealth() * .01f) return Value;
    const auto* ASC = Stats.GetOwningAbilitySystemComponent();
    const auto* Actor = ASC ? ASC->GetAvatarActor() : nullptr;
    if (Actor && Actor->HasAuthority())
        if (const auto* Lich = Actor->FindComponentByClass<UWHLichCombatAI>())
            return FMath::Max(Value, Lich->LastStandFloor(Stats.GetMaxHealth()));
    return Value;
}
}

void UWHCharacterAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const
{
    Super::PreAttributeBaseChange(Attribute, NewValue);
    if (Attribute == GetHealthAttribute())
        NewValue = ProtectLastStandHealth(*this, NewValue);
}

void UWHCharacterAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);

	if (Attribute == GetHealthAttribute())
	{
		NewValue = FMath::Clamp(ProtectLastStandHealth(*this, NewValue), 0.f, GetMaxHealth());
	}
	else if (Attribute == GetManaAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxMana());
	}
	else if (Attribute == GetCriticalChanceAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, 1.f);
	}
	else if (Attribute == GetAttackSpeedAttribute())
	{
		// ADR-002: 공격간격 = 기본간격 / Max(AttackSpeed, 0.1) — 0 나눗셈 방지
		NewValue = FMath::Max(NewValue, 0.1f);
	}
	else if (Attribute == GetAttackPowerAttribute() || Attribute == GetDefenseAttribute() || Attribute == GetMoveSpeedAttribute())
	{
		NewValue = FMath::Max(NewValue, 0.f);
	}
	else if (Attribute == GetProjectileCountAttribute())
	{
		NewValue = FMath::Max(NewValue, 1.f);
	}
	else if (Attribute == GetSkillCooldownReductionPercentAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, 0.9f);
	}
	else if (Attribute == GetSkill1CoefficientAttribute() || Attribute == GetSkill2CoefficientAttribute()
		|| Attribute == GetDamageTakenMultiplierAttribute())
	{
		NewValue = FMath::Max(NewValue, 0.f);
	}
	else if (Attribute == GetCriticalDamageAttribute())
	{
		NewValue = FMath::Max(NewValue, 1.f);
	}
	else if (Attribute == GetDamageReductionAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, 0.9f);
	}
}

void UWHCharacterAttributeSet::OnRep_Health(const FGameplayAttributeData& OldHealth)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, Health, OldHealth);
}

void UWHCharacterAttributeSet::OnRep_MaxHealth(const FGameplayAttributeData& OldMaxHealth)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, MaxHealth, OldMaxHealth);
}

void UWHCharacterAttributeSet::OnRep_Mana(const FGameplayAttributeData& OldMana)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, Mana, OldMana);
}

void UWHCharacterAttributeSet::OnRep_MaxMana(const FGameplayAttributeData& OldMaxMana)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, MaxMana, OldMaxMana);
}

void UWHCharacterAttributeSet::OnRep_AttackPower(const FGameplayAttributeData& OldAttackPower)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, AttackPower, OldAttackPower);
}

void UWHCharacterAttributeSet::OnRep_Defense(const FGameplayAttributeData& OldDefense)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, Defense, OldDefense);
}

void UWHCharacterAttributeSet::OnRep_AttackSpeed(const FGameplayAttributeData& OldAttackSpeed)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, AttackSpeed, OldAttackSpeed);
}

void UWHCharacterAttributeSet::OnRep_MoveSpeed(const FGameplayAttributeData& OldMoveSpeed)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, MoveSpeed, OldMoveSpeed);
}

void UWHCharacterAttributeSet::OnRep_CriticalChance(const FGameplayAttributeData& OldCriticalChance)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, CriticalChance, OldCriticalChance);
}

void UWHCharacterAttributeSet::OnRep_ProjectileCount(const FGameplayAttributeData& OldProjectileCount)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, ProjectileCount, OldProjectileCount);
}

void UWHCharacterAttributeSet::OnRep_ProjectileBonusCount(const FGameplayAttributeData& OldProjectileBonusCount)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, ProjectileBonusCount, OldProjectileBonusCount);
}

void UWHCharacterAttributeSet::OnRep_SkillCooldownReductionPercent(const FGameplayAttributeData& OldSkillCooldownReductionPercent)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, SkillCooldownReductionPercent, OldSkillCooldownReductionPercent);
}

void UWHCharacterAttributeSet::OnRep_Skill1Coefficient(const FGameplayAttributeData& OldSkill1Coefficient)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, Skill1Coefficient, OldSkill1Coefficient);
}

void UWHCharacterAttributeSet::OnRep_Skill2Coefficient(const FGameplayAttributeData& OldSkill2Coefficient)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, Skill2Coefficient, OldSkill2Coefficient);
}

void UWHCharacterAttributeSet::OnRep_CriticalDamage(const FGameplayAttributeData& OldCriticalDamage)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, CriticalDamage, OldCriticalDamage);
}

void UWHCharacterAttributeSet::OnRep_DamageIncrease(const FGameplayAttributeData& OldDamageIncrease)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, DamageIncrease, OldDamageIncrease);
}

void UWHCharacterAttributeSet::OnRep_BasicAttackDamageIncrease(const FGameplayAttributeData& OldBasicAttackDamageIncrease)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, BasicAttackDamageIncrease, OldBasicAttackDamageIncrease);
}

void UWHCharacterAttributeSet::OnRep_Skill1DamageIncrease(const FGameplayAttributeData& OldSkill1DamageIncrease)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, Skill1DamageIncrease, OldSkill1DamageIncrease);
}

void UWHCharacterAttributeSet::OnRep_Skill2DamageIncrease(const FGameplayAttributeData& OldSkill2DamageIncrease)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, Skill2DamageIncrease, OldSkill2DamageIncrease);
}

void UWHCharacterAttributeSet::OnRep_EliteDamageIncrease(const FGameplayAttributeData& OldEliteDamageIncrease)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, EliteDamageIncrease, OldEliteDamageIncrease);
}

void UWHCharacterAttributeSet::OnRep_BossDamageIncrease(const FGameplayAttributeData& OldBossDamageIncrease)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, BossDamageIncrease, OldBossDamageIncrease);
}

void UWHCharacterAttributeSet::OnRep_DamageReduction(const FGameplayAttributeData& OldDamageReduction)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, DamageReduction, OldDamageReduction);
}

void UWHCharacterAttributeSet::OnRep_DamageTakenMultiplier(const FGameplayAttributeData& OldDamageTakenMultiplier)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWHCharacterAttributeSet, DamageTakenMultiplier, OldDamageTakenMultiplier);
}

bool UWHCharacterAttributeSet::IsSelfCost(const FGameplayEffectModCallbackData& Data)
{
	FGameplayTagContainer AssetTags;
	Data.EffectSpec.GetAllAssetTags(AssetTags);
	return AssetTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Damage.Type.SelfCost"), false));
}

bool UWHCharacterAttributeSet::PreGameplayEffectExecute(FGameplayEffectModCallbackData& Data)
{
	if (Data.EvaluatedData.Attribute == GetHealthAttribute())
	{
		// 회피 중엔 들어오는 피해를 막고, 회피로 씹었다는 연출(슬로우·잔상)을 띄운다
		// 자기 체력 소모(유물)는 피해가 아니라 회피 판정에 안 들어간다
		const FGameplayTag DodgingTag = FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"), false);
		if (Data.EvaluatedData.Magnitude < 0.f && Data.Target.HasMatchingGameplayTag(DodgingTag) && !IsSelfCost(Data))
		{
			AActor* AvatarActor = Data.Target.AbilityActorInfo.IsValid() ? Data.Target.AbilityActorInfo->AvatarActor.Get() : nullptr;
			if (AWHCharacter* Character = Cast<AWHCharacter>(AvatarActor))
			{
				Character->OnDamageDodged();
			}
			bPendingCriticalHit = false;
			return false;
		}
        // Includes ongoing damage effects applied before the vessel ritual began.
        static const FGameplayTag VesselShield = FGameplayTag::RequestGameplayTag(TEXT("State.Buff.Invulnerable.LichVessel"));
        if (Data.EvaluatedData.Magnitude < 0.f && Data.Target.HasMatchingGameplayTag(VesselShield))
        {
            bPendingCriticalHit = false;
            return false;
        }
		HealthBeforeExecute = GetHealth();
	}
	return Super::PreGameplayEffectExecute(Data);
}

void UWHCharacterAttributeSet::RecordHealthChange(const FGameplayEffectModCallbackData& Data, float HealthBefore) const
{
	const AActor* Target = Data.Target.AbilityActorInfo.IsValid() ? Data.Target.AbilityActorInfo->AvatarActor.Get() : nullptr;
	if (!Target || !Target->HasAuthority())
	{
		return;
	}

	const UAbilitySystemComponent* SourceASC = Data.EffectSpec.GetContext().GetOriginalInstigatorAbilitySystemComponent();
	const AActor* Source = SourceASC ? SourceASC->GetAvatarActor() : nullptr;
	const float Delta = GetHealth() - HealthBefore;

	if (const AWHCharacter* Player = Cast<AWHCharacter>(Target))
	{
		AWHPlayerState* PS = Player->GetPlayerState<AWHPlayerState>();
		if (!PS)
		{
			return;
		}
		if (Delta > 0.f)
		{
			PS->AddStat(EWHStatType::HealthHealed, FMath::RoundToInt64(Delta));
		}
		else if (Delta < 0.f)
		{
			const int64 Damage = FMath::RoundToInt64(-Delta);
			PS->AddStat(EWHStatType::DamageTaken, Damage);
			PS->MaxStat(EWHStatType::MaxHitTaken, Damage);
			if (const AWHMonsterCharacterBase* Monster = Cast<AWHMonsterCharacterBase>(Source))
			{
				PS->SetLastDamagerSpecies(Monster->GetSpeciesTag());
			}
			else if (Cast<AWHRoomTrapBase>(Source))
			{
				PS->SetLastDamagerSpecies(FGameplayTag::RequestGameplayTag(TEXT("Hazard.Trap")));
			}
		}
		return;
	}

	const AWHMonsterCharacterBase* Monster = Cast<AWHMonsterCharacterBase>(Target);
	const AWHCharacter* Attacker = Cast<AWHCharacter>(Source);
	AWHPlayerState* AttackerPS = Attacker ? Attacker->GetPlayerState<AWHPlayerState>() : nullptr;
	if (!Monster || !AttackerPS || Delta >= 0.f)
	{
		return;
	}

	const int64 Damage = FMath::RoundToInt64(-Delta);
	AttackerPS->AddStat(EWHStatType::DamageDealt, Damage);
	AttackerPS->MaxStat(EWHStatType::MaxHitDealt, Damage);

	// 막타: 이 한 방으로 체력이 0이 됨
	if (HealthBefore > 0.f && GetHealth() <= 0.f)
	{
		const FGameplayTag Species = Monster->GetSpeciesTag();
		AttackerPS->RecordMonsterKill(Species, Species.MatchesTag(WHMonsterTags::Species_Boss));
	}
}

void UWHCharacterAttributeSet::SendCombatText(const FGameplayEffectModCallbackData& Data, float HealthBefore, bool bCritical) const
{
	const AActor* Target = Data.Target.AbilityActorInfo.IsValid() ? Data.Target.AbilityActorInfo->AvatarActor.Get() : nullptr;
	if (!Target || !Target->HasAuthority() || HealthBefore <= 0.f)
	{
		return;
	}

	FVector HeadLocation = Target->GetActorLocation() + FVector(0.f, 0.f, Target->GetSimpleCollisionHalfHeight());
	// 프롭은 피벗이 바닥일 수 있어 메시 바운드 꼭대기에 띄운다 (체력바와 같은 기준)
	if (const AWHBreakableProp* Prop = Cast<AWHBreakableProp>(Target); Prop && Prop->PropMesh)
	{
		const FBoxSphereBounds& Bounds = Prop->PropMesh->Bounds;
		HeadLocation = Bounds.Origin + FVector(0.f, 0.f, Bounds.BoxExtent.Z);
	}
	// 피해는 깎인 만큼이 아니라 들어온 만큼 (막타 초과분 포함), 회복은 실제로 찬 만큼
	const int32 Damage = FMath::RoundToInt32(-Data.EvaluatedData.Magnitude);
	const int32 Healed = FMath::RoundToInt32(GetHealth() - HealthBefore);

	if (const AWHCharacter* Player = Cast<AWHCharacter>(Target))
	{
		AWHPlayerController* PC = Cast<AWHPlayerController>(Player->GetController());
		if (PC && Damage > 0)
		{
			PC->Client_ShowCombatText(HeadLocation, Damage, EWHCombatTextType::DamageTaken, FGameplayTag());
		}
		else if (PC && Healed > 0)
		{
			PC->Client_ShowCombatText(HeadLocation, Healed, EWHCombatTextType::Heal, FGameplayTag());
		}
		return;
	}

	const UAbilitySystemComponent* SourceASC = Data.EffectSpec.GetContext().GetOriginalInstigatorAbilitySystemComponent();
	const AWHCharacter* Attacker = SourceASC ? Cast<AWHCharacter>(SourceASC->GetAvatarActor()) : nullptr;
	AWHPlayerController* AttackerPC = Attacker ? Cast<AWHPlayerController>(Attacker->GetController()) : nullptr;
	if (AttackerPC && Damage > 0 && (Cast<AWHMonsterCharacterBase>(Target) || Cast<AWHBreakableProp>(Target)))
	{
		// 타격 표 줄이 피해 스펙에 실어 둔 맞는 소리 종류 (없으면 빈 태그 = 기본 소리)
		const FGameplayTagContainer HitSoundTags = Data.EffectSpec.GetDynamicAssetTags().Filter(FGameplayTagContainer(WHDamageTags::HitSound));
		AttackerPC->Client_ShowCombatText(HeadLocation, Damage,
			bCritical ? EWHCombatTextType::CriticalDealt : EWHCombatTextType::DamageDealt,
			HitSoundTags.IsEmpty() ? FGameplayTag() : HitSoundTags.First());
	}
}

void UWHCharacterAttributeSet::BroadcastHitDealt(const FGameplayEffectModCallbackData& Data, float HealthBefore) const
{
	AActor* Target = Data.Target.AbilityActorInfo.IsValid() ? Data.Target.AbilityActorInfo->AvatarActor.Get() : nullptr;
	if (!Target || !Target->HasAuthority() || HealthBefore <= 0.f || Data.EvaluatedData.Magnitude >= 0.f
		|| !Cast<AWHMonsterCharacterBase>(Target))
	{
		return;
	}

	const FGameplayEffectContextHandle& Context = Data.EffectSpec.GetContext();
	const UAbilitySystemComponent* SourceASC = Context.GetOriginalInstigatorAbilitySystemComponent();
	AWHCharacter* Attacker = SourceASC ? Cast<AWHCharacter>(SourceASC->GetAvatarActor()) : nullptr;
	if (!Attacker)
	{
		return;
	}

	FWHHitDealtMessageStruct Message;
	Message.Attacker = Attacker;
	Message.Target = Target;
	Message.SourceTags = *Data.EffectSpec.CapturedSourceTags.GetAggregatedTags();
	// 근접은 능력이 캐릭터에서 바로 스펙을 만든다(원인 = 캐릭터). 투사체·장판은 그 액터가 원인
	Message.bDirect = Context.GetEffectCauser() == Attacker;
	WHMessageTags::Broadcast(Attacker, WHMessageTags::Combat_HitDealt, Message);
}

void UWHCharacterAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	if (Data.EvaluatedData.Attribute == GetHealthAttribute())
	{
		SetHealth(FMath::Clamp(GetHealth(), 0.f, GetMaxHealth()));
		// 자기 체력 소모(유물)는 받은 피해 기록·피해 숫자·전투 상태·경직에서 뺀다
		const bool bSelfCost = Data.EvaluatedData.Magnitude < 0.f && IsSelfCost(Data);
		if (!bSelfCost)
		{
			RecordHealthChange(Data, HealthBeforeExecute);
			SendCombatText(Data, HealthBeforeExecute, bPendingCriticalHit);
			BroadcastHitDealt(Data, HealthBeforeExecute);
		}
		bPendingCriticalHit = false;

		AActor* AvatarActor = Data.Target.AbilityActorInfo.IsValid() ? Data.Target.AbilityActorInfo->AvatarActor.Get() : nullptr;
		AWHCharacter* Character = Cast<AWHCharacter>(AvatarActor);
		if (Character && !bSelfCost && GetHealth() < HealthBeforeExecute)
		{
			Character->EnterCombatState();
			// 지속 피해(독 등) 틱엔 경직하지 않는다
			FGameplayTagContainer DamageTags;
			Data.EffectSpec.GetAllAssetTags(DamageTags);
			const bool bDoT = DamageTags.HasTag(FGameplayTag::RequestGameplayTag(TEXT("Damage.Type.DoT"), false));
			if (!bDoT && GetHealth() > 0.f && GetMaxHealth() > 0.f)
			{
				Character->ReactToHit(Data.EffectSpec.GetContext(), (HealthBeforeExecute - GetHealth()) / GetMaxHealth());
			}
		}

		if (GetHealth() <= 0.f && Character)
		{
			Character->HandleDeath();
		}
	}
}
