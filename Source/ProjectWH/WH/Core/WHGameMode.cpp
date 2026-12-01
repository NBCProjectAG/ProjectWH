#include "WHGameMode.h"
#include "WHGameState.h"
#include "WHPlayerController.h"
#include "WHPlayerState.h"
#include "../Characters/WHCharacter.h"
#include "../Characters/WHHeroData.h"
#include "Engine/AssetManager.h"
#include "Flow/WHRunStateManagerComponent.h"
#include "Flow/WHRunStateBase.h"
#include "Flow/States/WHRunState_Staging.h"
#include "Flow/States/WHRunState_Floor.h"
#include "SaveGame/WHRunSaveGame.h"
#include "SaveGame/WHRunSaveSubsystem.h"
#include "WH/PCG/WHDungeonConfigData.h"
#include "WH/PCG/WHDungeonSettings.h"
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
	return ActiveDungeonConfig ? ActiveDungeonConfig->GetTotalFloors() : 0;
}

bool AWHGameMode::ShouldStartRunFlow() const
{
	return bStartRunFlow && (GetNetMode() == NM_DedicatedServer || bSoloRun);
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

void AWHGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	bSoloRun = GetNetMode() == NM_Standalone && UGameplayStatics::HasOption(Options, TEXT("Solo"));

	if (bSoloRun && UGameplayStatics::HasOption(Options, TEXT("Resume")))
	{
		ResumeSave = GetGameInstance()->GetSubsystem<UWHRunSaveSubsystem>()->LoadSuspendedRun();
		bResumeAtBonfire = ResumeSave && ResumeSave->Checkpoint == EWHRunCheckpointType::Bonfire;
		bResumedRun = ResumeSave != nullptr;
		if (!ResumeSave)
		{
			UE_LOG(LogGameMode, Warning, TEXT("[WHGameMode] ?Resume without a suspended run. Starting a new run."));
		}
	}
}

void AWHGameMode::InitGameState()
{
	Super::InitGameState();

	// 이어 하기: 시드/층은 다른 액터의 BeginPlay보다 먼저 맞춘다 (GameState는 InitGame 뒤에 생긴다)
	if (ResumeSave)
	{
		GetGameState<AWHGameState>()->LoadRunState(*ResumeSave);
	}
}

void AWHGameMode::StartPlay()
{
	// Hub 등 로컬 레벨도 이 GameMode를 쓰므로, 런은 데디서버나 솔로 런(?Solo)에서만 시작한다.
	// (에디터 PIE "Play As Client"도 데디서버로 뜨므로 그대로 테스트 가능)
	// 던전 설정은 층 모드 → 방 BP → 몬스터까지 하드 참조라 런을 돌릴 때만 올린다.
	// 넷 모드가 확정된 여기서 판정한다 (PIE 데디서버는 InitGame 시점에 아직 넷 드라이버가 없을 수 있다).
	const bool bRunFlow = ShouldStartRunFlow();
	if (bRunFlow)
	{
		ActiveDungeonConfig = DungeonConfigOverride ? DungeonConfigOverride.Get() : GetDefault<UWHDungeonSettings>()->DungeonConfig.LoadSynchronous();
	}

	Super::StartPlay();

	if (bRunFlow)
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
	else if (NumPlayers > 0 && !GetWorld()->bIsTearingDown)
	{
		// 남은 사람이 있을 때만 (솔로·맵 정리 중엔 할 일 없음). Logout 시점엔 나간 사람의 컨트롤러·캐릭터가 아직 목록에 남아 있어 다음 틱에 다시 판정한다
		GetWorldTimerManager().SetTimerForNextTick(this, &AWHGameMode::HandlePlayerLeft);
	}
}

void AWHGameMode::HandlePlayerLeft()
{
	// 나간 사람 캐릭터를 보던 관전자는 다른 생존자로
	UpdateSpectatorViewTargets();

	if (UWHRunStateBase* State = GetCurrentRunState())
	{
		State->OnPlayerLeft();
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

		// 클라가 보낸 영웅(UWHLocalPlayer가 붙임)은 등록된 것만. 로드가 끝나야 스폰된다 (PlayerCanRestart).
		// 이어 하기면 저장된 영웅으로
		const FPrimaryAssetId HeroId = UWHHeroData::MakeValidHeroId(ResumeSave ? ResumeSave->Player.HeroId.PrimaryAssetName.ToString() : UGameplayStatics::ParseOption(Options, TEXT("Hero")));
		WHPS->SetHeroId(HeroId);
		if (HeroId.IsValid())
		{
			// 이미 로드된 영웅이면 콜백이 지금(로그인 도중) 바로 불리므로 다음 틱으로 미룬다.
			// 그 사이 PostLogin이 스폰하면 HandleHeroLoaded는 폰이 있어 그냥 지나간다.
			const TWeakObjectPtr<APlayerController> WeakPlayer(NewPlayerController);
			UAssetManager::Get().LoadPrimaryAsset(HeroId, { UWHHeroData::GameBundle },
				FStreamableDelegate::CreateWeakLambda(this, [this, WeakPlayer]()
				{
					GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &AWHGameMode::HandleHeroLoaded, WeakPlayer));
				}));
		}
	}

	if (!LoadWaitTimeoutHandle.IsValid() && !bAllPlayersLoaded)
	{
		GetWorldTimerManager().SetTimer(LoadWaitTimeoutHandle, this, &AWHGameMode::HandleAllPlayersLoaded, LoadWaitTimeoutSeconds, false);
	}

	return Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);
}

const UWHHeroData* AWHGameMode::GetLoadedHeroData(const AController* Controller) const
{
	const AWHPlayerState* WHPS = Controller ? Controller->GetPlayerState<AWHPlayerState>() : nullptr;
	if (!WHPS || !WHPS->GetHeroId().IsValid())
	{
		return nullptr;
	}

	const UWHHeroData* HeroData = UAssetManager::Get().GetPrimaryAssetObject<UWHHeroData>(WHPS->GetHeroId());
	return HeroData && HeroData->PawnClass.Get() ? HeroData : nullptr;
}

void AWHGameMode::HandleHeroLoaded(TWeakObjectPtr<APlayerController> Player)
{
	APlayerController* PC = Player.Get();
	if (!PC)
	{
		return;
	}

	if (!GetLoadedHeroData(PC))
	{
		UE_LOG(LogGameMode, Error, TEXT("[WHGameMode] Hero data for %s failed to load (missing asset or PawnClass)"), *GetNameSafe(PC));
		return;
	}

	// 경기 시작 전이면 HandleMatchHasStarted가 전원을 스폰하니 여기선 경기 중 합류만
	if (IsMatchInProgress() && !PC->GetPawn() && PlayerCanRestart(PC))
	{
		RestartPlayer(PC);
	}
}

bool AWHGameMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
	// 영웅 없이 들어온 경우(기본 영웅 미설정)는 예전처럼 DefaultPawnClass로
	const AWHPlayerState* WHPS = Player ? Player->GetPlayerState<AWHPlayerState>() : nullptr;
	if (WHPS && WHPS->GetHeroId().IsValid() && !GetLoadedHeroData(Player))
	{
		return false;
	}
	return Super::PlayerCanRestart_Implementation(Player);
}

UClass* AWHGameMode::GetDefaultPawnClassForController_Implementation(AController* InController)
{
	if (const UWHHeroData* HeroData = GetLoadedHeroData(InController))
	{
		return HeroData->PawnClass.Get();
	}
	return Super::GetDefaultPawnClassForController_Implementation(InController);
}

APawn* AWHGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform)
{
	const UWHHeroData* HeroData = GetLoadedHeroData(NewPlayer);
	if (!HeroData)
	{
		return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, SpawnTransform);
	}

	FActorSpawnParameters SpawnInfo;
	SpawnInfo.Instigator = GetInstigator();
	SpawnInfo.ObjectFlags |= RF_Transient;
	SpawnInfo.bDeferConstruction = true;
	SpawnInfo.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	AWHCharacter* Character = GetWorld()->SpawnActor<AWHCharacter>(HeroData->PawnClass.Get(), SpawnTransform, SpawnInfo);
	if (!Character)
	{
		UE_LOG(LogGameMode, Warning, TEXT("[WHGameMode] Couldn't spawn hero %s"), *HeroData->GetPrimaryAssetId().ToString());
		return nullptr;
	}

	Character->SetHeroData(HeroData);
	Character->FinishSpawning(SpawnTransform);
	return Character;
}

void AWHGameMode::FinishRestartPlayer(AController* NewPlayer, const FRotator& StartRotation)
{
	Super::FinishRestartPlayer(NewPlayer, StartRotation);

	// 경기 시작 때 스폰은 BeginPlay 전이라 HandleMatchHasStarted가 맡는다. 여기선 그 뒤 스폰(영웅 로드가 늦은 경우)만
	if (GetWorld()->HasBegunPlay())
	{
		RestoreResumedPlayer(NewPlayer);
		if (UWHRunState_Floor* Floor = Cast<UWHRunState_Floor>(GetCurrentRunState()))
		{
			Floor->PlaceLatePlayer(NewPlayer);
		}
	}
}

void AWHGameMode::HandleMatchHasStarted()
{
	// 엔진이 전원을 스폰(RestartPlayer)한 다음 BeginPlay를 돌린다
	Super::HandleMatchHasStarted();

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		RestoreResumedPlayer(It->Get());
	}
}

void AWHGameMode::RestoreResumedPlayer(AController* NewPlayer)
{
	// 빙의가 끝나야 영웅 능력치·스킬이 들어가 있고, BeginPlay가 지나야 증강·퀵슬롯·장비 효과 컴포넌트가 준비된다
	AWHPlayerState* WHPS = ResumeSave && NewPlayer ? NewPlayer->GetPlayerState<AWHPlayerState>() : nullptr;
	if (WHPS && NewPlayer->GetPawn())
	{
		WHPS->LoadRunState(ResumeSave->Player);
		UE_LOG(LogGameMode, Log, TEXT("[WHGameMode] Restored %s from the floor %d checkpoint"), *WHPS->GetPlayerName(), ResumeSave->Floor);
		ResumeSave = nullptr;
	}
}

void AWHGameMode::SaveRunCheckpoint(EWHRunCheckpointType Checkpoint)
{
	if (!bSoloRun)
	{
		return;
	}

	// 아직 저장된 상태를 넣기 전이면 빈 상태로 덮어쓰게 된다
	if (ResumeSave)
	{
		UE_LOG(LogGameMode, Warning, TEXT("[WHGameMode] Skipped checkpoint: resumed player state isn't restored yet"));
		return;
	}

	const AWHGameState* WHGameState = GetGameState<AWHGameState>();
	const AWHPlayerState* WHPS = WHGameState && WHGameState->PlayerArray.Num() > 0 ? Cast<AWHPlayerState>(WHGameState->PlayerArray[0]) : nullptr;
	if (!WHPS)
	{
		return;
	}

	UWHRunSaveGame* SaveGame = NewObject<UWHRunSaveGame>(this);
	SaveGame->RunMap = UWorld::RemovePIEPrefix(GetWorld()->GetOutermost()->GetName());
	SaveGame->Checkpoint = Checkpoint;
	WHGameState->SaveRunState(*SaveGame);
	WHPS->SaveRunState(SaveGame->Player);
	GetGameInstance()->GetSubsystem<UWHRunSaveSubsystem>()->SaveSuspendedRun(SaveGame);
}

bool AWHGameMode::ConsumeResumeAtBonfire()
{
	const bool bResult = bResumeAtBonfire;
	bResumeAtBonfire = false;
	return bResult;
}

void AWHGameMode::ClearRunCheckpoint()
{
	if (bSoloRun)
	{
		GetGameInstance()->GetSubsystem<UWHRunSaveSubsystem>()->DeleteSuspendedRun();
	}
}

void AWHGameMode::NotifyPlayerLoaded(APlayerController* Player)
{
	AWHPlayerController* WHPlayer = Cast<AWHPlayerController>(Player);
	if (!WHPlayer)
	{
		return;
	}

	// 이미 출발한 뒤 들어온 사람(재접속 등)은 본인 로딩화면만 바로 걷어준다.
	// 아직 1층을 만드는 중이면 끝날 때 ReleaseLoadingScreens가 접속 중인 전원과 함께 걷는다.
	if (bAllPlayersLoaded)
	{
		if (bLoadingScreensReleased)
		{
			WHPlayer->Client_NotifyAllPeersReady();
		}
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

	UE_LOG(LogGameMode, Log, TEXT("[WHGameMode] All players loaded (%d loaded, expected %d)."),
		LoadedPlayers.Num(), ExpectedPartySize);

	if (UWHRunStateBase* State = GetCurrentRunState())
	{
		State->OnAllPlayersLoaded();
	}

	// 위에서 전이한 상태가 층 생성을 시작했으면(1층) 층이 준비될 때까지 레벨 로딩화면으로 덮어 둔다
	const UWHRunStateBase* Current = GetCurrentRunState();
	if (Current && Current->HoldsLoadingScreen())
	{
		UE_LOG(LogGameMode, Log, TEXT("[WHGameMode] Keeping loading screens up until %s finishes its transition"), *GetNameSafe(Current));
		return;
	}
	ReleaseLoadingScreens();
}

void AWHGameMode::ReleaseLoadingScreens()
{
	if (bLoadingScreensReleased)
	{
		return;
	}
	bLoadingScreensReleased = true;

	UE_LOG(LogGameMode, Log, TEXT("[WHGameMode] Releasing loading screens."));
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AWHPlayerController* WHPlayer = Cast<AWHPlayerController>(It->Get()))
		{
			WHPlayer->Client_NotifyAllPeersReady();
		}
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
