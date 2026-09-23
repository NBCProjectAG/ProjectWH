#include "WHFrontendFlowSubsystem.h"
#include "../SaveGame/WHLocalProgressSaveGame.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameplayTagsManager.h"
#include "TransitionScreenSubsystem.h"
#include "TransitionScreenTypes.h"

const FName UWHFrontendFlowSubsystem::MainMenuLevelName = TEXT("L_WH_MainMenu");
const FName UWHFrontendFlowSubsystem::TutorialPracticeLevelName = TEXT("L_WH_TutorialPractice");
const FName UWHFrontendFlowSubsystem::HubLevelName = TEXT("L_WH_Hub");

void UWHFrontendFlowSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	LocalProgress = UWHLocalProgressSaveGame::LoadOrCreate();
	CurrentPhase = EWHFrontendPhaseType::MainMenu;
}

void UWHFrontendFlowSubsystem::StartGameFlow()
{
	// 직업 선택은 매번 함 — 스킵 로직 없음.
	SetPhase(EWHFrontendPhaseType::CharacterSelect);
}

void UWHFrontendFlowSubsystem::ConfirmCharacterSelect()
{
	if (LocalProgress && LocalProgress->bHasWatchedIntro)
	{
		ProceedPastIntro();
	}
	else
	{
		SetPhase(EWHFrontendPhaseType::TutorialVideo);
	}
}

void UWHFrontendFlowSubsystem::CompleteTutorialVideo()
{
	if (LocalProgress)
	{
		LocalProgress->bHasWatchedIntro = true;
		LocalProgress->SaveProgress();
	}

	ProceedPastIntro();
}

void UWHFrontendFlowSubsystem::CompleteTutorialPractice()
{
	if (LocalProgress)
	{
		LocalProgress->bHasCompletedTutorialPractice = true;
		LocalProgress->SaveProgress();
	}

	ReturnToHub();
}

void UWHFrontendFlowSubsystem::ReturnToHub()
{
	TravelToLevel(HubLevelName, EWHFrontendPhaseType::Hub);
}

void UWHFrontendFlowSubsystem::ReturnToMainMenu()
{
	TravelToLevel(MainMenuLevelName, EWHFrontendPhaseType::MainMenu);
}

void UWHFrontendFlowSubsystem::ProceedPastIntro()
{
	if (LocalProgress && LocalProgress->bHasCompletedTutorialPractice)
	{
		TravelToLevel(HubLevelName, EWHFrontendPhaseType::Hub);
	}
	else
	{
		TravelToLevel(TutorialPracticeLevelName, EWHFrontendPhaseType::TutorialPractice);
	}
}

void UWHFrontendFlowSubsystem::SetPhase(EWHFrontendPhaseType NewPhase)
{
	const EWHFrontendPhaseType PreviousPhase = CurrentPhase;
	CurrentPhase = NewPhase;

	OnFrontendPhaseChanged.Broadcast(CurrentPhase, PreviousPhase);

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		const FGameplayTag PhaseChangedChannel = FGameplayTag::RequestGameplayTag(FName("Frontend.Phase.Changed"), false);
		if (PhaseChangedChannel.IsValid())
		{
			FWHFrontendPhaseChangedStruct Message;
			Message.NewPhase = CurrentPhase;
			Message.PreviousPhase = PreviousPhase;
			UGameplayMessageSubsystem::Get(this).BroadcastMessage(PhaseChangedChannel, Message);
		}
	}
}

void UWHFrontendFlowSubsystem::TravelToLevel(FName LevelName, EWHFrontendPhaseType NewPhase)
{
	SetPhase(NewPhase);

	if (UTransitionScreenSubsystem* TransitionSubsystem = GetGameInstance()->GetSubsystem<UTransitionScreenSubsystem>())
	{
		FTransitionRequest Request;
		const FString LevelString = LevelName.ToString();
		if (LevelString.StartsWith(TEXT("/")))
		{
			Request.TargetLevel = TSoftObjectPtr<UWorld>(FSoftObjectPath(LevelString));
		}
		else
		{
			// 패키지 경로를 가정하지 않고 FName 단축 이름을 전달하여 엔진의 기본 맵 탐색 메커니즘을 사용
			Request.TargetLevelName = LevelName;
		}
		Request.bPerformLocalOpenLevel = true;
		Request.bRequiresPeerSync = false;
		TransitionSubsystem->RequestTransition(Request);
	}
	else
	{
		UGameplayStatics::OpenLevel(this, LevelName);
	}
}
