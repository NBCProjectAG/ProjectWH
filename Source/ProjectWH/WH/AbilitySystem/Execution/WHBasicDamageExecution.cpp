


#include "WHBasicDamageExecution.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "GameplayTagContainer.h"
#include "ProjectWH.h"

namespace
{
    struct FWHBasicDamageCaptureStruct
    {
        DECLARE_ATTRIBUTE_CAPTUREDEF(AttackPower);
        DECLARE_ATTRIBUTE_CAPTUREDEF(Defense);
        DECLARE_ATTRIBUTE_CAPTUREDEF(Skill1Coefficient);
        DECLARE_ATTRIBUTE_CAPTUREDEF(Skill2Coefficient);

        FWHBasicDamageCaptureStruct()
        {
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, AttackPower, Source, false);
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, Defense, Target, false);
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, Skill1Coefficient, Source, false);
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, Skill2Coefficient, Source, false);
        }
    };

    const FWHBasicDamageCaptureStruct& GetDamageCaptures()
    {
        static FWHBasicDamageCaptureStruct Captures;
        return Captures;
    }
}

UWHBasicDamageExecution::UWHBasicDamageExecution()
{
    RelevantAttributesToCapture.Add(GetDamageCaptures().AttackPowerDef);
    RelevantAttributesToCapture.Add(GetDamageCaptures().DefenseDef);
    RelevantAttributesToCapture.Add(GetDamageCaptures().Skill1CoefficientDef);
    RelevantAttributesToCapture.Add(GetDamageCaptures().Skill2CoefficientDef);
}

void UWHBasicDamageExecution::Execute_Implementation(
    const FGameplayEffectCustomExecutionParameters& ExecutionParams,
    FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const
{
    const FGameplayEffectSpec& Spec = ExecutionParams.GetOwningSpec();

    FAggregatorEvaluateParameters EvaluateParams;
    EvaluateParams.SourceTags = Spec.CapturedSourceTags.GetAggregatedTags();
    EvaluateParams.TargetTags = Spec.CapturedTargetTags.GetAggregatedTags();

    float AttackPower = 0.f;
    float Defense = 0.f;
    float Skill1Coefficient = 1.f;
    float Skill2Coefficient = 1.f;

    const bool bHasAttackPower = ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(
        GetDamageCaptures().AttackPowerDef, EvaluateParams, AttackPower);
    const bool bHasDefense = ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(
        GetDamageCaptures().DefenseDef, EvaluateParams, Defense);
    ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(
        GetDamageCaptures().Skill1CoefficientDef, EvaluateParams, Skill1Coefficient);
    ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(
        GetDamageCaptures().Skill2CoefficientDef, EvaluateParams, Skill2Coefficient);

    if (!bHasAttackPower || !bHasDefense)
    {
        return;
    }

    // Skill1/Skill2 augment coefficients only apply to their own skill's damage — identified by
    // the Ability.Skill1/Ability.Skill2 source tag the ability stamps onto this effect's spec.
    float Coefficient = 1.f;
    if (EvaluateParams.SourceTags && EvaluateParams.SourceTags->HasTagExact(FGameplayTag::RequestGameplayTag(FName("Ability.Skill1"))))
    {
        Coefficient = Skill1Coefficient;
    }
    else if (EvaluateParams.SourceTags && EvaluateParams.SourceTags->HasTagExact(FGameplayTag::RequestGameplayTag(FName("Ability.Skill2"))))
    {
        Coefficient = Skill2Coefficient;
    }

    const float FinalDamage = FMath::Max(0.f, AttackPower * Coefficient - Defense);

    UE_LOG(LogProjectWHGAS, Log, TEXT("WHBasicDamageExecution: AttackPower=%.1f Coefficient=%.2f Defense=%.1f -> FinalDamage=%.1f"),
        AttackPower, Coefficient, Defense, FinalDamage);

    if (FinalDamage <= 0.f)
    {
        return;
    }

    OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(
        UWHCharacterAttributeSet::GetHealthAttribute(),
        EGameplayModOp::Additive,
        -FinalDamage));
}
