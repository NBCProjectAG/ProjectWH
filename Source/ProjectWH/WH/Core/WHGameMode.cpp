#include "WHGameMode.h"
#include "WHGameState.h"
#include "WHPlayerController.h"
#include "WHPlayerState.h"
#include "../Characters/WHCharacter.h"
#include "Flow/WHRunStateManagerComponent.h"
#include "Flow/WHRunStateBase.h"
#include "Flow/States/WHRunState_Staging.h"
#include "WH/PCG/WHDungeonConfigData.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/NetDriver.h"
#include "TimerManager.h"

AWHGameMode::AWHGameMode()
{
	GameStateClass = AWHGameState::StaticClass();
	PlayerControllerClass = AWHPlayerController::StaticClass();
	PlayerStateClass = AWHPlayerState::StaticClass();
	DefaultPawnClass = AWHCharacter::StaticClass();
}

int32 AWHGameMode::GetTotalFloors() const
{
	const int32 EffectiveChapterCount = DungeonConfig && !DungeonConfig->Chapters.IsEmpty()
		? DungeonConfig->Chapters.Num() : ChapterCount;
	return FloorsPerChapter * EffectiveChapterCount;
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
	if (bStartRunFlow && GetNetMode() == NM_DedicatedServer)
	{
		ChangeRunPhase(UWHRunState_Staging::StaticClass());
	}
}

int32 AWHGameMode::RejoinDeadPlayers(const AActor* Anchor)
{
	TArray<AWHCharacter*> DeadCharacters;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AWHCharacter* Character = It->IsValid() ? Cast<AWHCharacter>((*It)->GetPawn()) : nullptr;
		if (Character && Character->IsDead())
		{
			DeadCharacters.Add(Character);
		}
	}

	if (DeadCharacters.Num() == 0)
	{
		return 0;
	}

	for (AWHCharacter* Dead : DeadCharacters)
	{
		// 겹치면 TeleportTo가 근처 빈 자리로 밀어준다
		const FVector Location = Anchor
			? Anchor->GetActorLocation() - Anchor->GetActorForwardVector() * RejoinOffsetDistance
			: Dead->GetActorLocation();
		Dead->Revive(Location);
	}

	UpdateSpectatorViewTargets();
	return DeadCharacters.Num();
}

TArray<AWHCharacter*> AWHGameMode::GetAliveCharacters() const
{
	TArray<AWHCharacter*> AliveCharacters;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AWHCharacter* Character = It->IsValid() ? Cast<AWHCharacter>((*It)->GetPawn()) : nullptr;
		if (Character && !Character->IsDead())
		{
			AliveCharacters.Add(Character);
		}
	}
	return AliveCharacters;
}

AActor* AWHGameMode::GetSpectateTarget(const APlayerController* Spectator)
{
	// 블렌드 중엔 GetViewTarget()이 아직 이전 대상이라, 가고 있는 대상을 기준으로 삼는다 (연타 시 두 번째 클릭이 무시되지 않게)
	const APlayerCameraManager* CameraManager = Spectator->PlayerCameraManager;
	if (CameraManager && CameraManager->PendingViewTarget.Target)
	{
		return CameraManager->PendingViewTarget.Target;
	}
	return Spectator->GetViewTarget();
}

void AWHGameMode::CycleSpectateTarget(APlayerController* Spectator)
{
	const AWHCharacter* Own = Spectator ? Cast<AWHCharacter>(Spectator->GetPawn()) : nullptr;
	if (!Own || !Own->IsDead())
	{
		return;
	}

	const TArray<AWHCharacter*> AliveCharacters = GetAliveCharacters();
	if (AliveCharacters.Num() == 0)
	{
		return;
	}

	// 보던 팀원 다음 사람. 목록에 없으면(시체를 보던 중 등) 첫 번째부터.
	AActor* Current = GetSpectateTarget(Spectator);
	const int32 CurrentIndex = AliveCharacters.IndexOfByKey(Cast<AWHCharacter>(Current));
	AWHCharacter* Next = AliveCharacters[(CurrentIndex + 1) % AliveCharacters.Num()];
	if (Next != Current)
	{
		Spectator->SetViewTargetWithBlend(Next, SpectateBlendSeconds);
	}
}

void AWHGameMode::UpdateSpectatorViewTargets()
{
	const TArray<AWHCharacter*> AliveCharacters = GetAliveCharacters();
	AWHCharacter* FirstAlive = AliveCharacters.Num() > 0 ? AliveCharacters[0] : nullptr;

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		AWHCharacter* Own = PC ? Cast<AWHCharacter>(PC->GetPawn()) : nullptr;
		if (!Own)
		{
			continue;
		}

		// 서버에서 SetViewTarget하면 원격 클라에도 ClientSetViewTarget으로 전달된다
		if (!Own->IsDead())
		{
			if (PC->GetViewTarget() != Own)
			{
				PC->SetViewTargetWithBlend(Own, SpectateBlendSeconds);
			}
			continue;
		}

		// 보고 있던 팀원이 아직 살아 있으면 그대로 둔다
		const AWHCharacter* Current = Cast<AWHCharacter>(GetSpectateTarget(PC));
		if (Current && Current != Own && !Current->IsDead())
		{
			continue;
		}

		// 전멸이면 볼 사람이 없으니 보던 화면을 그대로 둔다 (곧 RunResult)
		if (FirstAlive)
		{
			PC->SetViewTargetWithBlend(FirstAlive, SpectateBlendSeconds);
		}
	}
}

void AWHGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (!ErrorMessage.IsEmpty() || GetNetMode() != NM_DedicatedServer)
	{
		return;
	}

	// 파티 ID가 없는 접속(에디터 PIE, 디버그 이동)은 빈 문자열끼리 한 파티로 본다
	const FString Party = UGameplayStatics::ParseOption(Options, TEXT("Party"));
	if (!ReservedParty.IsSet())
	{
		ReservedParty = Party;
		GetWorldTimerManager().SetTimer(ReservationCheckHandle, this, &AWHGameMode::CheckReservation, LoadWaitTimeoutSeconds, true);
		UE_LOG(LogGameMode, Log, TEXT("[WHGameMode] Reserved for party '%s'"), *Party);
		return;
	}

	if (ReservedParty.GetValue() != Party)
	{
		// UWHSessionSubsystem::HandleNetworkFailure가 이 문자열을 보고 다음 서버로 간다
		ErrorMessage = TEXT("Run.Busy");
		UE_LOG(LogGameMode, Log, TEXT("[WHGameMode] Rejected party '%s' (busy with '%s')"), *Party, *ReservedParty.GetValue());
	}
}

void AWHGameMode::CheckReservation()
{
	// 누군가 들어왔으면 이후는 Logout(마지막 퇴장 → 맵 재시작)이 예약을 푼다
	if (GetNumPlayers() > 0)
	{
		GetWorldTimerManager().ClearTimer(ReservationCheckHandle);
		return;
	}

	// 아직 맵 로딩 중인 연결이 있으면 기다린다
	const UNetDriver* NetDriver = GetWorld()->GetNetDriver();
	if (NetDriver && NetDriver->ClientConnections.Num() > 0)
	{
		return;
	}

	UE_LOG(LogGameMode, Log, TEXT("[WHGameMode] Nobody joined. Releasing reservation for party '%s'"), *ReservedParty.Get(FString()));
	ReservedParty.Reset();
	GetWorldTimerManager().ClearTimer(ReservationCheckHandle);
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

	// 로비가 넘긴 시드(방장 입력, 파티 전원 같은 값)와 파티 자리. 자리가 없으면(에디터 직접 실행 등) 접속 순서.
	if (UGameplayStatics::HasOption(Options, TEXT("Seed")))
	{
		GetGameState<AWHGameState>()->ApplyCustomSeed(UGameplayStatics::GetIntOption(Options, TEXT("Seed"), -1));
	}
	if (AWHPlayerState* WHPS = NewPlayerController->GetPlayerState<AWHPlayerState>())
	{
		WHPS->SetPartySlot(UGameplayStatics::GetIntOption(Options, TEXT("Slot"), GetNumPlayers()));
	}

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
	// 본인은 살아있는 팀원 시점으로, 이 사람을 보던 관전자는 다른 생존자로 넘어간다
	UpdateSpectatorViewTargets();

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

void AWHGameMode::NotifyStageCleared()
{
	if (UWHRunStateBase* State = GetCurrentRunState())
	{
		State->OnStageCleared();
	}
}

void AWHGameMode::NotifyBonfireRoomEntered(APlayerState* Player, AWHBonfire* Bonfire)
{
	if (UWHRunStateBase* State = GetCurrentRunState())
	{
		State->OnBonfireRoomEntered(Player, Bonfire);
	}
}

void AWHGameMode::NotifyFloorReady(APlayerController* Player, AActor* StartRoom)
{
	if (UWHRunStateBase* State = GetCurrentRunState())
	{
		State->OnFloorReady(Player, StartRoom);
	}
}

void AWHGameMode::NotifyBonfireInteracted(APlayerState* Player)
{
	if (UWHRunStateBase* State = GetCurrentRunState())
	{
		State->OnBonfireInteracted(Player);
	}
}

void AWHGameMode::NotifyPortalVoteRequested(APlayerState* Player)
{
	if (UWHRunStateBase* State = GetCurrentRunState())
	{
		State->OnPortalVoteRequested(Player);
	}
}

void AWHGameMode::NotifyPortalVote(APlayerState* Player, bool bAgree)
{
	if (UWHRunStateBase* State = GetCurrentRunState())
	{
		State->OnPortalVote(Player, bAgree);
	}
}
