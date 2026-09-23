


#include "WHBasicDamageExecution.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"

namespace
{
    struct FWHBasicDamageCaptureStruct
    {
        DECLARE_ATTRIBUTE_CAPTUREDEF(AttackPower);
        DECLARE_ATTRIBUTE_CAPTUREDEF(Defense);

        FWHBasicDamageCaptureStruct()
        {
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, AttackPower, Source, false);
            DEFINE_ATTRIBUTE_CAPTUREDEF(UWHCharacterAttributeSet, Defense, Target, false);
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

    const bool bHasAttackPower = ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(
        GetDamageCaptures().AttackPowerDef, EvaluateParams, AttackPower);
    const bool bHasDefense = ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(
        GetDamageCaptures().DefenseDef, EvaluateParams, Defense);

    if (!bHasAttackPower || !bHasDefense)
    {
        return;
    }

    const float FinalDamage = FMath::Max(0.f, AttackPower - Defense);
    if (FinalDamage <= 0.f)
    {
        return;
    }

    OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(
        UWHCharacterAttributeSet::GetHealthAttribute(),
        EGameplayModOp::Additive,
        -FinalDamage));
}
