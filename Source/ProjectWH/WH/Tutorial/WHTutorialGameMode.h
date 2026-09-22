#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "WHTutorialTypes.h"
#include "WHTutorialGameMode.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FWHOnTutorialStepChangedDelegate, EWHTutorialStepType, NewStep, EWHTutorialStepType, PreviousStep);

/**
 * AWHTutorialGameMode
 * Lightweight single-player GameMode for the solo practice tutorial level (L_WH_TutorialPractice).
 * Manages the linear progression of tutorial training steps (Move -> Attack -> Dodge -> Parry -> Portal).
 * No replication: purely client-local progression before matchmaking opens.
 */
UCLASS()
class PROJECTWH_API AWHTutorialGameMode : public AGameMode
{
	GENERATED_BODY()

public:
	AWHTutorialGameMode();

	// Advances to the next step if the current step matches ExpectedCurrentStep.
	UFUNCTION(BlueprintCallable, Category = "Tutorial")
	bool AdvanceStep(EWHTutorialStepType ExpectedCurrentStep);

	// Completes practice tutorial: marks save game flag and travels to Hub via UWHFrontendFlowSubsystem.
	UFUNCTION(BlueprintCallable, Category = "Tutorial")
	void FinishTutorialAndTravelToHub();

	UFUNCTION(BlueprintPure, Category = "Tutorial")
	EWHTutorialStepType GetCurrentStep() const { return CurrentStep; }

	UPROPERTY(BlueprintAssignable, Category = "Tutorial")
	FWHOnTutorialStepChangedDelegate OnTutorialStepChanged;

protected:
	virtual void BeginPlay() override;

private:
	void BroadcastStepChanged(EWHTutorialStepType NewStep, EWHTutorialStepType PreviousStep);

	UPROPERTY(VisibleAnywhere, Category = "Tutorial")
	EWHTutorialStepType CurrentStep = EWHTutorialStepType::None;
};
