#include "WHCombatStatics.h"
#include "WH/Core/WHSettingsAssetUtils.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GameplayEffect.h"
#include "WHCombatSettings.h"
#include "WHDamageTypes.h"
#include "WH/AbilitySystem/Component/WHAugmentComponent.h"
#include "WH/Characters/WHCharacter.h"
#include "Camera/CameraShakeBase.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"

FGameplayTag FWHCombatStatics::ResolveTag(const FGameplayTag& CachedTag, const TCHAR* FallbackTagName)
{
	return CachedTag.IsValid() ? CachedTag : FGameplayTag::RequestGameplayTag(FallbackTagName, false);
}

bool FWHCombatStatics::IsInvulnerable(UAbilitySystemComponent* TargetASC)
{
	if (!TargetASC)
	{
		return false;
	}

	const FGameplayTag InvulnerableTag = FGameplayTag::RequestGameplayTag(TEXT("State.Buff.Invulnerable"), false);
	return InvulnerableTag.IsValid() && TargetASC->HasMatchingGameplayTag(InvulnerableTag);
}

bool FWHCombatStatics::TryApplyParryStagger(
	UAbilitySystemComponent* TargetASC,
	const FGameplayTag& ParryTelegraphTag,
	const FGameplayEffectSpecHandle& StaggerSpec,
	const AActor* TargetActor)
{
	if (!TargetASC || !ParryTelegraphTag.IsValid() || !TargetASC->HasMatchingGameplayTag(ParryTelegraphTag))
	{
		return false;
	}

	UE_LOG(LogTemp, Verbose, TEXT("[WHCombat] Parry counter triggered on %s"), *GetNameSafe(TargetActor));

	if (StaggerSpec.IsValid())
	{
		TargetASC->ApplyGameplayEffectSpecToSelf(*StaggerSpec.Data.Get());
	}

	return true;
}

bool FWHCombatStatics::ApplyMagicDamage(
	AActor* Instigator,
	AActor* EffectCauser,
	UAbilitySystemComponent* TargetASC,
	TSubclassOf<UGameplayEffect> DamageEffectClass,
	const FGameplayTagContainer& SourceAbilityTags,
	FName DamageId,
	float DamageScale)
{
	if (!TargetASC || !DamageEffectClass)
	{
		return false;
	}

	UAbilitySystemComponent* SourceASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Instigator);
	if (!SourceASC)
	{
		return false;
	}

	FGameplayEffectContextHandle ContextHandle = SourceASC->MakeEffectContext();
	ContextHandle.AddInstigator(Instigator, EffectCauser);
	FGameplayEffectSpecHandle DamageSpec = SourceASC->MakeOutgoingSpec(DamageEffectClass, 1.0f, ContextHandle);
	if (!DamageSpec.IsValid())
	{
		return false;
	}

	const FGameplayTag MagicDamageTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Damage.Magic"), false);
	if (MagicDamageTag.IsValid())
	{
		DamageSpec.Data->AddDynamicAssetTag(MagicDamageTag);
	}
	DamageSpec.Data->CapturedSourceTags.GetSpecTags().AppendTags(SourceAbilityTags);
	if (!DamageId.IsNone())
	{
		StampDamageRow(*DamageSpec.Data.Get(), DamageId, Instigator);
		if (DamageScale != 1.f)
		{
			const float Coefficient = DamageSpec.Data->GetSetByCallerMagnitude(WHDamageTags::SetByCaller_Coefficient, false, 0.f);
			const float Flat = DamageSpec.Data->GetSetByCallerMagnitude(WHDamageTags::SetByCaller_Flat, false, 0.f);
			DamageSpec.Data->SetSetByCallerMagnitude(WHDamageTags::SetByCaller_Coefficient, Coefficient * DamageScale);
			DamageSpec.Data->SetSetByCallerMagnitude(WHDamageTags::SetByCaller_Flat, Flat * DamageScale);
		}
	}
	TargetASC->ApplyGameplayEffectSpecToSelf(*DamageSpec.Data.Get());
	return true;
}

bool FWHCombatStatics::StampDamageRow(FGameplayEffectSpec& Spec, FName DamageId, const AActor* Instigator)
{
	const UDataTable* Table = GetMutableDefault<UWHCombatSettings>()->GetDamageTable();
	if (!Table || DamageId.IsNone())
	{
		return false;
	}

	// 스킬 칸 피해면 그 칸 티어 줄이 먼저 (예: Cosmic_S1_Bolt → Cosmic_S1_Bolt_T2)
	const FWHDamageRowStruct* Row = nullptr;
	const AWHCharacter* Character = Cast<AWHCharacter>(Instigator);
	const UWHAugmentComponent* Augments = Character ? Character->GetAugmentComponent() : nullptr;
	if (Augments)
	{
		const FGameplayTagContainer& SpecTags = Spec.CapturedSourceTags.GetSpecTags();
		for (const TCHAR* SlotTagName : { TEXT("Ability.Skill1"), TEXT("Ability.Skill2") })
		{
			const FGameplayTag SlotTag = FGameplayTag::RequestGameplayTag(SlotTagName);
			const int32 Tier = SpecTags.HasTagExact(SlotTag) ? Augments->GetAppliedSkillTier(SlotTag) : 0;
			if (Tier > 0)
			{
				Row = Table->FindRow<FWHDamageRowStruct>(FName(*FString::Printf(TEXT("%s_T%d"), *DamageId.ToString(), Tier)), TEXT("StampDamageRow"), false);
				break;
			}
		}
	}
	if (!Row)
	{
		Row = Table->FindRow<FWHDamageRowStruct>(DamageId, TEXT("StampDamageRow"), false);
	}
	if (!Row)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHCombat] DamageId %s not found in %s"), *DamageId.ToString(), *GetNameSafe(Table));
		return false;
	}

	Spec.SetSetByCallerMagnitude(WHDamageTags::SetByCaller_Coefficient, Row->Coefficient);
	Spec.SetSetByCallerMagnitude(WHDamageTags::SetByCaller_Flat, Row->FlatDamage);
	if (Row->bCanCrit)
	{
		Spec.AddDynamicAssetTag(WHDamageTags::Property_CanCrit);
	}
	if (Row->bIgnoreDefense)
	{
		Spec.AddDynamicAssetTag(WHDamageTags::Property_IgnoreDefense);
	}
	if (Row->ElementTag.IsValid())
	{
		Spec.AddDynamicAssetTag(Row->ElementTag);
	}
	Spec.AppendDynamicAssetTags(Row->DamageTypeTags);
	if (Row->HitSoundTag.IsValid())
	{
		Spec.AddDynamicAssetTag(Row->HitSoundTag);
	}
	return true;
}

bool FWHCombatStatics::ApplyRowDamage(AActor* Instigator, AActor* EffectCauser, UAbilitySystemComponent* TargetASC, FName DamageId,
	const FHitResult* Hit, float CoefficientScale)
{
	UAbilitySystemComponent* SourceASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Instigator);
	UWHCombatSettings* Settings = GetMutableDefault<UWHCombatSettings>();
	if (!TargetASC || !SourceASC || DamageId.IsNone())
	{
		return false;
	}
	if (!Settings->LoadedRowDamageEffect)
	{
		Settings->LoadedRowDamageEffect = WHKeepSettingsAsset(Settings->RowDamageEffect.LoadSynchronous());
	}
	if (!Settings->LoadedRowDamageEffect)
	{
		return false;
	}

	FGameplayEffectContextHandle Context = SourceASC->MakeEffectContext();
	Context.AddInstigator(Instigator, EffectCauser);
	if (Hit)
	{
		Context.AddHitResult(*Hit);
	}
	const FGameplayEffectSpecHandle Spec = SourceASC->MakeOutgoingSpec(Settings->LoadedRowDamageEffect, 1.f, Context);
	if (!Spec.IsValid() || !StampDamageRow(*Spec.Data.Get(), DamageId, Instigator))
	{
		return false;
	}
	if (CoefficientScale != 1.f)
	{
		const float Coefficient = Spec.Data->GetSetByCallerMagnitude(WHDamageTags::SetByCaller_Coefficient, false, 0.f);
		Spec.Data->SetSetByCallerMagnitude(WHDamageTags::SetByCaller_Coefficient, Coefficient * CoefficientScale);
	}
	TargetASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	return true;
}

void FWHCombatStatics::PlayCameraShake(const UObject* WorldContext, int32 Level, const FVector& Epicenter)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	UWHCombatSettings* Settings = GetMutableDefault<UWHCombatSettings>();
	if (Level <= 0 || !World || World->GetNetMode() == NM_DedicatedServer || !Settings->ShakeLevelScales.IsValidIndex(Level - 1))
	{
		return;
	}
	if (!Settings->LoadedShakeClass)
	{
		Settings->LoadedShakeClass = WHKeepSettingsAsset(Settings->ShakeClass.LoadSynchronous());
	}
	if (!Settings->LoadedShakeClass)
	{
		return;
	}

	// 이 머신에서 화면을 가진 플레이어만 (리슨 서버·분할 화면이면 여럿)
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!PC || !PC->IsLocalController() || !PC->PlayerCameraManager)
		{
			continue;
		}
		const float Distance = FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), Epicenter);
		const float Falloff = 1.0f - FMath::GetRangePct(Settings->ShakeInnerRadius, FMath::Max(Settings->ShakeOuterRadius, Settings->ShakeInnerRadius + 1.0f), Distance);
		const float Scale = Settings->ShakeLevelScales[Level - 1] * FMath::Clamp(Falloff, 0.0f, 1.0f);
		if (Scale > 0.0f)
		{
			PC->PlayerCameraManager->StartCameraShake(Settings->LoadedShakeClass, Scale);
		}
	}
}

bool FWHCombatStatics::ApplyStagger(AActor* Instigator, UAbilitySystemComponent* TargetASC, float Duration, int32 ImpulseLevel)
{
	UWHCombatSettings* Settings = GetMutableDefault<UWHCombatSettings>();
	if (!TargetASC || Duration <= 0.0f || !Settings->StaggerDurationTag.IsValid())
	{
		return false;
	}
	if (!Settings->LoadedStaggerEffect)
	{
		Settings->LoadedStaggerEffect = WHKeepSettingsAsset(Settings->StaggerEffect.LoadSynchronous());
	}
	if (!Settings->LoadedStaggerEffect)
	{
		return false;
	}

	FGameplayEffectContextHandle Context = TargetASC->MakeEffectContext();
	Context.AddInstigator(Instigator, Instigator);
	// GE 레벨 = 휘청임 세기 단계 (경직 GA가 읽는다)
	const FGameplayEffectSpecHandle Spec = TargetASC->MakeOutgoingSpec(Settings->LoadedStaggerEffect, FMath::Max(0, ImpulseLevel), Context);
	if (!Spec.IsValid())
	{
		return false;
	}

	Spec.Data->SetSetByCallerMagnitude(Settings->StaggerDurationTag, Duration);
	TargetASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
	return true;
}
