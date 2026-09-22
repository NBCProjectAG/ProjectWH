#pragma once

#include "CoreMinimal.h"
#include "WHTutorialTypes.generated.h"

/**
 * EWHTutorialStepType
 * Steps for the solo practice tutorial level (L_WH_TutorialPractice).
 * Evaluated linearly in local solo environment.
 */
UENUM(BlueprintType)
enum class EWHTutorialStepType : uint8
{
	None = 0,
	Movement,        // Move to designated trigger
	BasicAttack,     // Perform 3 basic attacks on training dummy
	PerfectDodge,    // Perform perfect dodge (RMB) on incoming attack
	Parry,           // Parry red telegraph attack (LMB) to stagger dummy
	Complete         // Practice complete; exit portal unlocked
};

/**
 * FWHTutorialStepChangedStruct
 * Payload broadcasted via GMR (Tutorial.Step.Changed) and delegate
 * when tutorial progression advances.
 */
USTRUCT(BlueprintType)
struct FWHTutorialStepChangedStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Tutorial")
	EWHTutorialStepType NewStep = EWHTutorialStepType::None;

	UPROPERTY(BlueprintReadOnly, Category = "Tutorial")
	EWHTutorialStepType PreviousStep = EWHTutorialStepType::None;
};
