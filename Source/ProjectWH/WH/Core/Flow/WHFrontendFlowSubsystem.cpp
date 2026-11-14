#include "WHFrontendFlowSubsystem.h"
#include "../SaveGame/WHLocalProgressSaveGame.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Core/Loading/WHLoadingSubsystem.h"
#include "WH/Characters/WHHeroData.h"
#include "WH/Characters/WHHeroSettings.h"
#include "WH/UI/Core/WHUISettings.h"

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

bool UWHFrontendFlowSubsystem::SetSelectedHero(FPrimaryAssetId HeroId)
{
	if (!UWHHeroData::IsReleasedHero(HeroId))
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHFrontendFlow] SetSelectedHero rejected %s: not a released hero"), *HeroId.ToString());
		return false;
	}
	SelectedHeroId = HeroId;
	return true;
}

void UWHFrontendFlowSubsystem::ConfirmCharacterSelect()
{
	// 인트로 영상이 아직 없으면(설정 비어 있음) 영상 단계를 건너뛴다. 본 것으로 저장하지는 않는다 (나중에 영상이 생기면 처음 유저는 보게)
	const bool bHasIntroVideo = !GetDefault<UWHUISettings>()->IntroVideo.IsNull();
	if (!bHasIntroVideo || (LocalProgress && LocalProgress->bHasWatchedIntro))
	{
		ProceedPastIntro();
	}
	else
	{
		SetPhase(EWHFrontendPhaseType::TutorialVideo);
	}
}

void UWHFrontendFlowSubsystem::CancelCharacterSelect()
{
	if (CurrentPhase == EWHFrontendPhaseType::CharacterSelect)
	{
		SetPhase(EWHFrontendPhaseType::MainMenu);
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
