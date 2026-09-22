#include "WHTutorialGameMode.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Core/WHPlayerController.h"
#include "WH/Core/WHPlayerState.h"
#include "WH/Core/Flow/WHFrontendFlowSubsystem.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameplayTagsManager.h"

AWHTutorialGameMode::AWHTutorialGameMode()
{
	PlayerControllerClass = AWHPlayerController::StaticClass();
	PlayerStateClass = AWHPlayerState::StaticClass();
	DefaultPawnClass = AWHCharacter::StaticClass();
}

void AWHTutorialGameMode::BeginPlay()
{
	Super::BeginPlay();

	const EWHTutorialStepType PreviousStep = CurrentStep;
	CurrentStep = EWHTutorialStepType::Movement;
	BroadcastStepChanged(CurrentStep, PreviousStep);
}

bool AWHTutorialGameMode::AdvanceStep(EWHTutorialStepType ExpectedCurrentStep)
{
	if (CurrentStep != ExpectedCurrentStep)
	{
		return false;
	}

	const uint8 NextStepInt = static_cast<uint8>(CurrentStep) + 1;
	if (NextStepInt > static_cast<uint8>(EWHTutorialStepType::Complete))
	{
		return false;
	}

	const EWHTutorialStepType PreviousStep = CurrentStep;
	CurrentStep = static_cast<EWHTutorialStepType>(NextStepInt);

	BroadcastStepChanged(CurrentStep, PreviousStep);
	return true;
}

void AWHTutorialGameMode::FinishTutorialAndTravelToHub()
{
	if (CurrentStep != EWHTutorialStepType::Complete)
	{
		UE_LOG(LogGameMode, Warning, TEXT("[WHTutorialGameMode] FinishTutorialAndTravelToHub ignored: CurrentStep (%d) is not Complete"), static_cast<int32>(CurrentStep));
		return;
	}

	if (UGameInstance* GI = GetGameInstance())
	{
		if (UWHFrontendFlowSubsystem* FrontendSubsystem = GI->GetSubsystem<UWHFrontendFlowSubsystem>())
		{
			FrontendSubsystem->CompleteTutorialPractice();
		}
	}
}

void AWHTutorialGameMode::BroadcastStepChanged(EWHTutorialStepType NewStep, EWHTutorialStepType PreviousStep)
{
	OnTutorialStepChanged.Broadcast(NewStep, PreviousStep);

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		const FGameplayTag Channel = FGameplayTag::RequestGameplayTag(FName("Tutorial.Step.Changed"), false);
		if (Channel.IsValid())
		{
			FWHTutorialStepChangedStruct Payload;
			Payload.NewStep = NewStep;
			Payload.PreviousStep = PreviousStep;
			UGameplayMessageSubsystem::Get(this).BroadcastMessage(Channel, Payload);
		}
	}
}
