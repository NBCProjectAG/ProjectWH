#include "WHFrontendFlowSubsystem.h"
#include "../SaveGame/WHLocalProgressSaveGame.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Core/Loading/WHLoadingSubsystem.h"
#include "WH/Characters/WHHeroSettings.h"

const FName UWHFrontendFlowSubsystem::MainMenuLevelName = TEXT("L_MainMenu");
const FName UWHFrontendFlowSubsystem::TutorialPracticeLevelName = TEXT("L_Tutorial");
const FName UWHFrontendFlowSubsystem::HubLevelName = TEXT("L_Hub");

void UWHFrontendFlowSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	LocalProgress = UWHLocalProgressSaveGame::LoadOrCreate();
	CurrentPhase = EWHFrontendPhaseType::MainMenu;
}

FPrimaryAssetId UWHFrontendFlowSubsystem::GetSelectedHeroId() const
{
	return SelectedHeroId.IsValid() ? SelectedHeroId : GetDefault<UWHHeroSettings>()->DefaultHero;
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

	FWHFrontendPhaseChangedStruct Message;
	Message.NewPhase = CurrentPhase;
	Message.PreviousPhase = PreviousPhase;
	WHMessageTags::Broadcast(this, WHMessageTags::Frontend_PhaseChanged, Message);
}

void UWHFrontendFlowSubsystem::TravelToLevel(FName LevelName, EWHFrontendPhaseType NewPhase)
{
	SetPhase(NewPhase);

	if (UWHLoadingSubsystem* LoadingSubsystem = GetGameInstance()->GetSubsystem<UWHLoadingSubsystem>())
	{
		LoadingSubsystem->OpenLevel(LevelName);
	}
}
