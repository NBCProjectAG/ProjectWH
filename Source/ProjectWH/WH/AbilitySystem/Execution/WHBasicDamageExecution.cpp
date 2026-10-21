#include "WHBasicDamageExecution.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Combat/WHCombatSettings.h"
#include "WH/Combat/WHDamageTypes.h"
#include "WH/Core/WHGameState.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameplayTagContainer.h"
#include "ProjectWH.h"

namespace
{
    struct FWHBasicDamageCaptureStruct
    {
        DECLARE_ATTRIBUTE_CAPTUREDEF(AttackPower);
        DECLARE_ATTRIBUTE_CAPTUREDEF(Skill1Coefficient);
        DECLARE_ATTRIBUTE_CAPTUREDEF(Skill2Coefficient);
        DECLARE_ATTRIBUTE_CAPTUREDEF(CriticalChance);
        DECLARE_ATTRIBUTE_CAPTUREDEF(CriticalDamage);
        DECLARE_ATTRIBUTE_CAPTUREDEF(DamageIncrease);
        DECLARE_ATTRIBUTE_CAPTUREDEF(BasicAttackDamageIncrease);
        DECLARE_ATTRIBUTE_CAPTUREDEF(Skill1DamageIncrease);
        DECLARE_ATTRIBUTE_CAPTUREDEF(Skill2DamageIncrease);
        DECLARE_ATTRIBUTE_CAPTUREDEF(EliteDamageIncrease);
        DECLARE_ATTRIBUTE_CAPTUREDEF(BossDamageIncrease);
        DECLARE_ATTRIBUTE_CAPTUREDEF(Defense);
        DECLARE_ATTRIBUTE_CAPTUREDEF(DamageReduction);
        DECLARE_ATTRIBUTE_CAPTUREDEF(DamageTakenMultiplier);

        FWHBasicDamageCaptureStruct()
        {
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, AttackPower, Source, false);
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, Skill1Coefficient, Source, false);
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, Skill2Coefficient, Source, false);
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, CriticalChance, Source, false);
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, CriticalDamage, Source, false);
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, DamageIncrease, Source, false);
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, BasicAttackDamageIncrease, Source, false);
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, Skill1DamageIncrease, Source, false);
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, Skill2DamageIncrease, Source, false);
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, EliteDamageIncrease, Source, false);
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, BossDamageIncrease, Source, false);
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, Defense, Target, false);
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, DamageReduction, Target, false);
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, DamageTakenMultiplier, Target, false);
        }
    };

    const FWHBasicDamageCaptureStruct& GetDamageCaptures()
    {
        static FWHBasicDamageCaptureStruct Captures;
        return Captures;
    }

    float Capture(const FGameplayEffectCustomExecutionParameters& Params, const FGameplayEffectAttributeCaptureDefinition& Def,
        const FAggregatorEvaluateParameters& EvaluateParams, float Default)
    {
        float Value = Default;
        Params.AttemptCalculateCapturedAttributeMagnitude(Def, EvaluateParams, Value);
        return Value;
    }
}

UWHBasicDamageExecution::UWHBasicDamageExecution()
{
    const FWHBasicDamageCaptureStruct& C = GetDamageCaptures();
    for (const FGameplayEffectAttributeCaptureDefinition& Def : {
        C.AttackPowerDef, C.Skill1CoefficientDef, C.Skill2CoefficientDef, C.CriticalChanceDef, C.CriticalDamageDef,
        C.DamageIncreaseDef, C.BasicAttackDamageIncreaseDef, C.Skill1DamageIncreaseDef, C.Skill2DamageIncreaseDef,
        C.EliteDamageIncreaseDef, C.BossDamageIncreaseDef, C.DefenseDef, C.DamageReductionDef, C.DamageTakenMultiplierDef })
    {
        RelevantAttributesToCapture.Add(Def);
    }
}

void UWHBasicDamageExecution::Execute_Implementation(
    const FGameplayEffectCustomExecutionParameters& ExecutionParams,
    FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const
{
    const FGameplayEffectSpec& Spec = ExecutionParams.GetOwningSpec();
    const FWHBasicDamageCaptureStruct& C = GetDamageCaptures();

    FAggregatorEvaluateParameters EvaluateParams;
    EvaluateParams.SourceTags = Spec.CapturedSourceTags.GetAggregatedTags();
    EvaluateParams.TargetTags = Spec.CapturedTargetTags.GetAggregatedTags();

    float AttackPower = 0.f;
    if (!ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(C.AttackPowerDef, EvaluateParams, AttackPower))
    {
        return;
    }

    static const FGameplayTag Skill1Tag = FGameplayTag::RequestGameplayTag(TEXT("Ability.Skill1"));
    static const FGameplayTag Skill2Tag = FGameplayTag::RequestGameplayTag(TEXT("Ability.Skill2"));
    static const FGameplayTag BasicAttackTag = FGameplayTag::RequestGameplayTag(TEXT("Ability.Attack.Basic"));
    const FGameplayTagContainer* SourceTags = EvaluateParams.SourceTags;
    const bool bSkill1 = SourceTags && SourceTags->HasTagExact(Skill1Tag);
    const bool bSkill2 = !bSkill1 && SourceTags && SourceTags->HasTagExact(Skill2Tag);
    const bool bBasicAttack = !bSkill1 && !bSkill2 && SourceTags && SourceTags->HasTagExact(BasicAttackTag);

    // ① 기본 피해. 타격 표 줄이 붙은 피해는 그 계수, 아직 줄이 없는 피해는 예전처럼 칸 계수 어트리뷰트
    const float RowCoefficient = Spec.GetSetByCallerMagnitude(WHDamageTags::SetByCaller_Coefficient, false, -1.f);
    float Coefficient = RowCoefficient;
    if (RowCoefficient < 0.f)
    {
        Coefficient = bSkill1 ? Capture(ExecutionParams, C.Skill1CoefficientDef, EvaluateParams, 1.f)
            : bSkill2 ? Capture(ExecutionParams, C.Skill2CoefficientDef, EvaluateParams, 1.f)
            : 1.f;
    }
    const float FlatDamage = Spec.GetSetByCallerMagnitude(WHDamageTags::SetByCaller_Flat, false, 0.f);
    const float BaseDamage = AttackPower * Coefficient + FlatDamage;
    if (BaseDamage <= 0.f)
    {
        return;
    }

    // ② 합 칸: 해당하는 피해 증가 %를 전부 더한다
    const FGameplayTagContainer* TargetTags = EvaluateParams.TargetTags;
    float Increase = Capture(ExecutionParams, C.DamageIncreaseDef, EvaluateParams, 0.f);
    if (bBasicAttack)
    {
        Increase += Capture(ExecutionParams, C.BasicAttackDamageIncreaseDef, EvaluateParams, 0.f);
    }
    else if (bSkill1)
    {
        Increase += Capture(ExecutionParams, C.Skill1DamageIncreaseDef, EvaluateParams, 0.f);
    }
    else if (bSkill2)
    {
        Increase += Capture(ExecutionParams, C.Skill2DamageIncreaseDef, EvaluateParams, 0.f);
    }
    if (TargetTags && TargetTags->HasTag(WHDamageTags::Grade_Elite))
    {
        Increase += Capture(ExecutionParams, C.EliteDamageIncreaseDef, EvaluateParams, 0.f);
    }
    else if (TargetTags && TargetTags->HasTag(WHDamageTags::Grade_Boss))
    {
        Increase += Capture(ExecutionParams, C.BossDamageIncreaseDef, EvaluateParams, 0.f);
    }
    const float IncreaseMultiplier = FMath::Max(0.f, 1.f + Increase);

    // ④ 방어: 플레이어는 방어력을 K ÷ (K + 방어)로, 몬스터는 받는 피해 감소 %로 (양쪽 다 해당하면 둘 다)
    FGameplayTagContainer AssetTags;
    Spec.GetAllAssetTags(AssetTags);
    float DefenseMultiplier = 1.f;
    int32 Floor = 1;
    if (!AssetTags.HasTagExact(WHDamageTags::Property_IgnoreDefense))
    {
        const UAbilitySystemComponent* TargetASC = ExecutionParams.GetTargetAbilitySystemComponent();
        const UWorld* World = TargetASC ? TargetASC->GetWorld() : nullptr;
        const AWHGameState* GameState = World ? World->GetGameState<AWHGameState>() : nullptr;
        Floor = GameState ? FMath::Max(1, GameState->GetCurrentFloor()) : 1;

        UWHCombatSettings* Settings = GetMutableDefault<UWHCombatSettings>();
        const float K = FMath::Max(1.f, Settings->GetFloorCurveValue(Settings->DefenseConstantCurveRow, Floor, Settings->DefaultDefenseConstant));
        const float Defense = FMath::Max(0.f, Capture(ExecutionParams, C.DefenseDef, EvaluateParams, 0.f));
        const float Reduction = FMath::Clamp(Capture(ExecutionParams, C.DamageReductionDef, EvaluateParams, 0.f), 0.f, 0.9f);
        DefenseMultiplier = K / (K + Defense) * (1.f - Reduction);
    }

    // ⑤ 치명타: 치명 가능한 타격만 서버에서 한 번 굴린다
    float CritMultiplier = 1.f;
    if (AssetTags.HasTagExact(WHDamageTags::Property_CanCrit)
        && FMath::FRand() < Capture(ExecutionParams, C.CriticalChanceDef, EvaluateParams, 0.f))
    {
        CritMultiplier = FMath::Max(1.f, Capture(ExecutionParams, C.CriticalDamageDef, EvaluateParams, 1.5f));
    }

    // ⑥ 맞는 쪽의 받는 피해 배율 (그로기, 취약, 피해 감소 버프)
    const float TakenMultiplier = FMath::Max(0.f, Capture(ExecutionParams, C.DamageTakenMultiplierDef, EvaluateParams, 1.f));

    // 흔들림: 같은 타격도 맞을 때마다 ±DamageVariance 안에서 조금씩 다르게
    const UWHCombatSettings* CombatSettings = GetDefault<UWHCombatSettings>();
    const float Variance = FMath::FRandRange(1.f - CombatSettings->DamageVariance, 1.f + CombatSettings->DamageVariance);

    const float FinalDamage = FMath::Max(CombatSettings->MinimumDamage,
        FMath::RoundToFloat(BaseDamage * IncreaseMultiplier * DefenseMultiplier * CritMultiplier * TakenMultiplier * Variance));

    UE_LOG(LogProjectWHGAS, Log,
        TEXT("WHBasicDamageExecution: ATK=%.0f Coef=%.2f%s Flat=%.0f Inc=x%.2f Def=x%.2f(Floor %d) Crit=x%.2f Taken=x%.2f Var=x%.3f -> %.0f"),
        AttackPower, Coefficient, RowCoefficient < 0.f ? TEXT("(legacy)") : TEXT(""), FlatDamage, IncreaseMultiplier,
        DefenseMultiplier, Floor, CritMultiplier, TakenMultiplier, Variance, FinalDamage);

    if (FinalDamage <= 0.f)
    {
        return;
    }

    // 치명타 여부는 바로 이어지는 체력 반영(맞는 쪽 AttributeSet)이 전투 숫자 색으로 쓴다
    if (const UAbilitySystemComponent* TargetASC = ExecutionParams.GetTargetAbilitySystemComponent())
    {
        if (const UWHCharacterAttributeSet* TargetSet = TargetASC->GetSet<UWHCharacterAttributeSet>())
        {
            TargetSet->MarkPendingCriticalHit(CritMultiplier > 1.f);
        }
    }

    OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(
        UWHCharacterAttributeSet::GetHealthAttribute(),
        EGameplayModOp::Additive,
        -FinalDamage));
}
