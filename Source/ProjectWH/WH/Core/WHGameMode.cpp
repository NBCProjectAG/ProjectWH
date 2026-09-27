#include "WHGameMode.h"
#include "WHGameState.h"
#include "WHPlayerController.h"
#include "WHPlayerState.h"
#include "../Characters/WHCharacter.h"
#include "Flow/WHRunStateManagerComponent.h"
#include "Flow/WHRunStateBase.h"
#include "Flow/States/WHRunState_Staging.h"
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

void AWHGameMode::StartPlay()
{
	Super::StartPlay();

	// Hub 등 로컬 레벨도 이 GameMode를 쓰므로, 런은 데디서버에서만 시작한다.
	// (에디터 PIE "Play As Client"도 데디서버로 뜨므로 그대로 테스트 가능)
	if (GetNetMode() == NM_DedicatedServer)
	{
		ChangeRunPhase(UWHRunState_Staging::StaticClass());
	}
}

void AWHGameMode::Logout(AController* Exiting)
{
	Super::Logout(Exiting);

	// 고정 데디서버는 파티가 바뀌어도 프로세스가 그대로라, 이전 런의 페이즈/로딩 판정이 남아 있으면 다음 파티가 진행 불가.
	// Logout 콜백 도중 ServerTravel하지 않도록 다음 틱으로 미룬다.
	if (GetNetMode() == NM_DedicatedServer && NumPlayers == 0)
	{
		UE_LOG(LogGameMode, Log, TEXT("[WHGameMode] Last player left. Restarting map for the next party."));
		GetWorldTimerManager().SetTimerForNextTick(this, &AGameMode::RestartGame);
	}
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
