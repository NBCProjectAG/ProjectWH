#include "WHGameMode.h"
#include "WHGameState.h"
#include "WHPlayerController.h"
#include "WHPlayerState.h"
#include "../Characters/WHCharacter.h"
#include "Flow/WHRunStateManagerComponent.h"
#include "Flow/WHRunStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

AWHGameMode::AWHGameMode()
{
	GameStateClass = AWHGameState::StaticClass();
	PlayerControllerClass = AWHPlayerController::StaticClass();
	PlayerStateClass = AWHPlayerState::StaticClass();
	DefaultPawnClass = AWHCharacter::StaticClass();
}

void AWHGameMode::ChangeRunPhase(TSubclassOf<UWHRunStateBase> NewPhaseStateClass)
{
	if (AWHGameState* WHGameState = GetGameState<AWHGameState>())
	{
		if (UWHRunStateManagerComponent* Manager = WHGameState->GetRunStateManagerComponent())
		{
			Manager->ChangeState(NewPhaseStateClass);
		}
	}
}

UWHRunStateBase* AWHGameMode::GetCurrentRunState() const
{
	const AWHGameState* WHGameState = GetGameState<AWHGameState>();
	const UWHRunStateManagerComponent* Manager = WHGameState ? WHGameState->GetRunStateManagerComponent() : nullptr;
	return Manager ? Manager->GetCurrentStateInstance() : nullptr;
}

FString AWHGameMode::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal)
{
	ExpectedPartySize = FMath::Max(ExpectedPartySize, UGameplayStatics::GetIntOption(Options, TEXT("PartySize"), 0));

	if (!LoadWaitTimeoutHandle.IsValid() && !bAllPlayersLoaded)
	{
		GetWorldTimerManager().SetTimer(LoadWaitTimeoutHandle, this, &AWHGameMode::HandleAllPlayersLoaded, LoadWaitTimeoutSeconds, false);
	}

	return Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);
}

void AWHGameMode::NotifyPlayerLoaded(APlayerController* Player)
{
	AWHPlayerController* WHPlayer = Cast<AWHPlayerController>(Player);
	if (!WHPlayer)
	{
		return;
	}

	// 이미 출발한 뒤 들어온 사람(재접속 등)은 본인 로딩화면만 바로 걷어준다
	if (bAllPlayersLoaded)
	{
		WHPlayer->Client_NotifyAllPeersReady();
		return;
	}

	LoadedPlayers.Add(WHPlayer);

	const int32 RequiredCount = FMath::Max(ExpectedPartySize, GetNumPlayers());
	UE_LOG(LogGameMode, Log, TEXT("[WHGameMode] Player loaded (%d/%d)"), LoadedPlayers.Num(), RequiredCount);
	if (LoadedPlayers.Num() >= RequiredCount)
	{
		HandleAllPlayersLoaded();
	}
}

void AWHGameMode::HandleAllPlayersLoaded()
{
	if (bAllPlayersLoaded)
	{
		return;
	}
	bAllPlayersLoaded = true;
	GetWorldTimerManager().ClearTimer(LoadWaitTimeoutHandle);

	UE_LOG(LogGameMode, Log, TEXT("[WHGameMode] All players loaded (%d loaded, expected %d). Releasing loading screens."),
		LoadedPlayers.Num(), ExpectedPartySize);

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AWHPlayerController* WHPlayer = Cast<AWHPlayerController>(It->Get()))
		{
			WHPlayer->Client_NotifyAllPeersReady();
		}
	}

	if (UWHRunStateBase* State = GetCurrentRunState())
	{
		State->OnAllPlayersLoaded();
	}
}

void AWHGameMode::NotifyPlayerDied(APlayerState* Player, APawn* DeadPawn)
{
	if (UWHRunStateBase* State = GetCurrentRunState())
	{
		State->OnPlayerDied(Player, DeadPawn);
	}
}

void AWHGameMode::NotifyBossDefeated(AActor* Boss)
{
	if (UWHRunStateBase* State = GetCurrentRunState())
	{
		State->OnBossDefeated(Boss);
	}
}

void AWHGameMode::NotifyPortalEntered(APlayerState* Player)
{
	if (UWHRunStateBase* State = GetCurrentRunState())
	{
		State->OnPortalEntered(Player);
	}
}

void AWHGameMode::NotifyCutsceneFinished()
{
	if (UWHRunStateBase* State = GetCurrentRunState())
	{
		State->OnCutsceneFinished();
	}
}

void AWHGameMode::NotifyStageCleared()
{
	if (UWHRunStateBase* State = GetCurrentRunState())
	{
		State->OnStageCleared();
	}
}
