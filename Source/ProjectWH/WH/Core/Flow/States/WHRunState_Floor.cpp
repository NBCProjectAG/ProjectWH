#include "WHRunState_Floor.h"
#include "WHRunState_Bonfire.h"
#include "WH/Core/WHGameMode.h"
#include "WH/Core/WHGameState.h"
#include "WH/Core/WHPlayerController.h"
#include "WH/Core/Flow/WHRunStateManagerComponent.h"
#include "WH/Core/SaveGame/WHRunSaveGame.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Interaction/WHBonfirePortal.h"
#include "WH/Interaction/WHLootComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/PCG/WHDungeonConfigData.h"
#include "WH/PCG/WHFloorModeData.h"
#include "WH/PCG/WHRoomComponent.h"
#include "WH/PCG/WHRoomProgression.h"
#include "WH/PCG/WHRoomSpotComponent.h"
#include "WH/Record/WHRunRecordComponent.h"
#include "Generation/DungeonGenerator.h"
#include "Rooms/DungeonRoomBase.h"
#include "GridInventoryPickup.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "LevelSequence.h"
#include "MovieScene.h"
#include "MovieSceneTimeHelpers.h"
#include "TimerManager.h"

namespace
{
	float GetSequenceSeconds(const TSoftObjectPtr<ULevelSequence>& Sequence)
	{
		const ULevelSequence* Loaded = Sequence.LoadSynchronous();
		const UMovieScene* MovieScene = Loaded ? Loaded->GetMovieScene() : nullptr;
		if (!MovieScene)
		{
			return 0.f;
		}
		const int32 Frames = UE::MovieScene::DiscreteSize(MovieScene->GetPlaybackRange());
		return static_cast<float>(MovieScene->GetTickResolution().AsSeconds(FFrameTime(Frames)));
	}

	/** 방 가운데 바닥, 방 안쪽(+X)을 보는 방향. 방 원점은 입구(Back) 가장자리다 */
	FTransform GetRoomCenter(const ADungeonRoomBase* Room)
	{
		const FTransform RoomTransform = Room->GetActorTransform();
		return FTransform(FRotator(0.f, RoomTransform.Rotator().Yaw, 0.f),
			RoomTransform.TransformPosition(FVector(Room->RoomDimensions.Depth * 0.5f, 0.f, 0.f)));
	}

	FTransform GetSpotOrCenter(const ADungeonRoomBase* Room, EWHRoomSpotType Type)
	{
		const TArray<UWHRoomSpotComponent*> Spots = UWHRoomSpotComponent::FindSpots(Room, Type);
		return Spots.Num() > 0 ? Spots[0]->GetComponentTransform() : GetRoomCenter(Room);
	}

	/** 이번 지역의 조명 환경만 남긴다. 다른 지역의 환경은 지우고, 없으면 스폰한다 */
	void ApplyRegionLighting(UWorld* World, const UWHDungeonConfigData& Config, const FWHRegionConfig* Region)
	{
		TSet<UClass*> EnvironmentClasses;
		for (const FWHRegionConfig& Each : Config.Regions)
		{
			if (Each.LightingEnvironmentClass)
			{
				EnvironmentClasses.Add(Each.LightingEnvironmentClass);
			}
		}

		UClass* Wanted = Region ? Region->LightingEnvironmentClass.Get() : nullptr;
		bool bHasWanted = false;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (!EnvironmentClasses.Contains(It->GetClass()))
			{
				continue;
			}
			if (!bHasWanted && It->GetClass() == Wanted)
			{
				bHasWanted = true;
				continue;
			}
			It->Destroy();
		}

		if (Wanted && !bHasWanted)
		{
			World->SpawnActor<AActor>(Wanted);
		}
	}
}

void UWHRunState_Floor::OnEnterState(AWHGameState* InGameState)
{
	Super::OnEnterState(InGameState);

	const AWHGameMode* GameMode = InGameState->GetWorld()->GetAuthGameMode<AWHGameMode>();
	Config = GameMode ? GameMode->GetDungeonConfig() : nullptr;

	const int32 NextFloor = InGameState->GetCurrentFloor() + 1;
	const FWHRegionConfig* Region = Config ? Config->GetRegionForFloor(NextFloor) : nullptr;
	static const TArray<TObjectPtr<UWHFloorModeData>> NoFloorModes;
	InGameState->AdvanceFloor(Config ? Config->GetModeCandidatesForFloor(NextFloor) : NoFloorModes);

	TActorIterator<ADungeonGenerator> It(InGameState->GetWorld());
	Generator = It ? *It : nullptr;
	if (!Config || !Generator.IsValid() || !InGameState->GetCurrentFloorMode())
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHRunState_Floor] Floor %d is not generated (DungeonConfig=%s Region=%s Generator=%s Mode=%s)"),
			InGameState->GetCurrentFloor(), *GetNameSafe(Config), Region ? *Region->RegionName.ToString() : TEXT("(none)"),
			*GetNameSafe(Generator.Get()), *GetNameSafe(InGameState->GetCurrentFloorMode()));
		return;
	}

	// 시드는 AdvanceFloor에서 고정되므로 반드시 그 뒤에 생성
	BeginFloorTransition();
}

void UWHRunState_Floor::OnExitState()
{
	PendingStartRoomPlayers.Reset();
	if (const AWHGameState* GS = GetGameState())
	{
		GS->GetWorldTimerManager().ClearTimer(TransitionTimerHandle);
	}

	// 생성 도중 층이 끝나면(전멸 등) 뒤늦은 완료 알림을 받지 않는다
	if (ADungeonGenerator* Gen = Generator.Get())
	{
		Gen->OnDungeonGenerated.RemoveDynamic(this, &UWHRunState_Floor::HandleDungeonGenerated);
	}

	if (Progression)
	{
		Progression->Stop();
		Progression = nullptr;
	}

	// 전환 도중 끝나면 화면/캐릭터/입력을 되돌린다
	if (bPlayersInTransit)
	{
		SetPlayersInTransit(false);
	}
	if (bMoveInputBlocked)
	{
		SetMoveInputBlocked(false);
	}

	Super::OnExitState();
}

void UWHRunState_Floor::BeginFloorTransition()
{
	AWHGameState* GS = GetGameState();
	SetMoveInputBlocked(true);

	// 2층부터: 화톳불 방 포탈로 들어가는 컷신이 끝난 뒤 생성 (컷신 중에 방이 사라지지 않게).
	// 포탈이 없으면(이어 하기로 중간 층부터 시작) 들어가는 컷신 없이 바로.
	TActorIterator<AWHBonfirePortal> Portal(GS->GetWorld());
	const float EnterSeconds = GS->GetCurrentFloor() > 1 && Portal ? GetSequenceSeconds(Config->PortalEnterSequence) : 0.f;
	if (EnterSeconds <= 0.f)
	{
		GenerateFloor();
		return;
	}

	PlayCutsceneForAll(EWHBonfireCutsceneType::PortalEnter, Config->PortalEnterSequence, Portal->GetActorTransform());
	GS->GetWorldTimerManager().SetTimer(TransitionTimerHandle, this, &UWHRunState_Floor::GenerateFloor, EnterSeconds, false);
}

void UWHRunState_Floor::GenerateFloor()
{
	AWHGameState* GS = GetGameState();
	ADungeonGenerator* Gen = Generator.Get();
	if (!GS || !Gen)
	{
		return;
	}

	// 생성(이전 층 삭제 포함)은 암전 + 캐릭터 숨김 뒤에서
	SetPlayersInTransit(true);
	for (FConstPlayerControllerIterator It = GS->GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AWHPlayerController* PC = Cast<AWHPlayerController>(It->Get()))
		{
			PC->SetActiveTorchRoom(nullptr);
		}
	}

	// 이전 층 미니맵은 생성기가 방을 지우기 전에 (결과 화면/시드 탭)
	GS->GetRunRecordComponent()->CaptureFloorMap(GS->GetCurrentFloor() - 1);

	// 이전 층에 떨어진 아이템 (생성기가 만든 방/콘텐츠는 생성기가 치운다)
	for (TActorIterator<AGridInventoryPickup> It(GS->GetWorld()); It; ++It)
	{
		It->Destroy();
	}

	const int32 DungeonSeed = GS->GetDungeonSeed(GS->GetCurrentFloor());
	UE_LOG(LogTemp, Log, TEXT("[WHRunState_Floor] Generating floor %d (%s, dungeon seed %d)"),
		GS->GetCurrentFloor(), *GetNameSafe(GS->GetCurrentFloorMode()), DungeonSeed);

	Gen->OnDungeonGenerated.AddUniqueDynamic(this, &UWHRunState_Floor::HandleDungeonGenerated);
	const FWHRegionConfig* Region = Config->GetRegionForFloor(GS->GetCurrentFloor());
	ApplyRegionLighting(GS->GetWorld(), *Config, Region);
	GS->SetMusicSet(Region ? Region->Music.Get() : nullptr);
	Gen->GenerateWithLayout(Config->MakeLayout(GS->GetCurrentFloorMode()), DungeonSeed);
}

void UWHRunState_Floor::HandleDungeonGenerated(bool bSuccess)
{
	ADungeonGenerator* Gen = Generator.Get();
	AWHGameState* GS = GetGameState();
	if (!Gen || !GS)
	{
		return;
	}
	Gen->OnDungeonGenerated.RemoveDynamic(this, &UWHRunState_Floor::HandleDungeonGenerated);

	ADungeonRoomBase* StartRoom = Gen->GetStartRoom();
	if (!StartRoom)
	{
		FinishFloorTransition();
		return;
	}

	// 시작 방이 각 클라에 도착한 뒤에 옮긴다. 먼저 옮기면 캐릭터의 발밑(새 방 바닥)을 클라가 몰라서
	// 위치 보정을 버리고, 남의 캐릭터가 계속 떨어지는 것으로 보인다.
	bAwaitingFloorReady = true;
	FloorReadyPlayers.Reset();

	// 한 명이 느리거나 끊겨도 나머지가 암전 속에 갇히지 않게.
	// 로컬 플레이어(스탠드얼론/리슨)는 아래 SetFloorStartRoom 안에서 바로 응답해 끝내므로, 그 전에 걸어야 끝날 때 같이 풀린다.
	constexpr float FloorReadyTimeoutSeconds = 5.0f;
	GS->GetWorldTimerManager().SetTimer(TransitionTimerHandle, this, &UWHRunState_Floor::FinishFloorTransition, FloorReadyTimeoutSeconds, false);

	for (FConstPlayerControllerIterator It = GS->GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AWHPlayerController* PC = Cast<AWHPlayerController>(It->Get()))
		{
			PC->SetFloorStartRoom(StartRoom);
		}
	}
	TryFinishFloorTransition();
}

void UWHRunState_Floor::OnFloorReady(APlayerController* Player, AActor* StartRoom)
{
	// 이전 층 시작 방에 대한 늦은 응답은 무시
	const ADungeonGenerator* Gen = Generator.Get();
	if (!bAwaitingFloorReady || !Gen || StartRoom != Gen->GetStartRoom())
	{
		return;
	}

	FloorReadyPlayers.Add(Player);
	TryFinishFloorTransition();
}

void UWHRunState_Floor::TryFinishFloorTransition()
{
	// 로컬 플레이어(스탠드얼론/리슨)는 SetFloorStartRoom 도중에 바로 응답해서 이미 끝났을 수 있다
	if (!bAwaitingFloorReady)
	{
		return;
	}

	for (FConstPlayerControllerIterator It = GetGameState()->GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (!FloorReadyPlayers.Contains(It->Get()))
		{
			return;
		}
	}

	GetGameState()->GetWorldTimerManager().ClearTimer(TransitionTimerHandle);
	FinishFloorTransition();
}

void UWHRunState_Floor::FinishFloorTransition()
{
	ADungeonGenerator* Gen = Generator.Get();
	AWHGameState* GS = GetGameState();
	if (!Gen || !GS)
	{
		return;
	}

	if (bAwaitingFloorReady && FloorReadyPlayers.Num() < GS->GetWorld()->GetNumPlayerControllers())
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHRunState_Floor] Start room reached only %d/%d client(s) before timeout — starting anyway"),
			FloorReadyPlayers.Num(), GS->GetWorld()->GetNumPlayerControllers());
	}
	bAwaitingFloorReady = false;

	ADungeonRoomBase* StartRoom = Gen->GetStartRoom();
	if (StartRoom)
	{
		SpawnStartFeature(StartRoom);
		SpawnStarterCorpse(StartRoom);
		MovePlayersToStartRoom(StartRoom);
	}
	SetPlayersInTransit(false);

	Progression = NewObject<UWHRoomProgression>(this);
	Progression->OnAdvanceCountdownChanged.AddUObject(this, &UWHRunState_Floor::RefreshPayload);
	Progression->Start(Gen, GS->GetCurrentFloorMode(), Config);

	// 이어 하기(화톳불 체크포인트): 시작 방 대신 화톳불 방에서. 방이 시작되면 바로 Bonfire로 넘어가 이 상태는 끝난다
	AWHGameMode* GameMode = GS->GetWorld()->GetAuthGameMode<AWHGameMode>();
	if (GameMode && GameMode->ConsumeResumeAtBonfire() && Progression->StartAtBonfireRoom())
	{
		return;
	}
	for (FConstPlayerControllerIterator It = GS->GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AWHPlayerController* PC = Cast<AWHPlayerController>(It->Get()))
		{
			PC->SetActiveTorchRoom(StartRoom);
		}
	}

	if (UWHRoomComponent* StartRoomComponent = StartRoom ? StartRoom->FindComponentByClass<UWHRoomComponent>() : nullptr)
	{
		StartRoomComponent->StartRoom();
	}

	SetMoveInputBlocked(false);

	// 1층 포함 매 층: 시작 방에서 빠져나오는 컷신 (컷신 재생 중엔 컷신이 조작을 막는다)
	if (StartRoom)
	{
		PlayCutsceneForAll(EWHBonfireCutsceneType::PortalExit, Config->PortalExitSequence, GetSpotOrCenter(StartRoom, EWHRoomSpotType::PortalExit));
	}

	// 솔로 중단 저장: 이어 하면 같은 시드로 이 층을 다시 만들어 시작 방부터
	if (GameMode)
	{
		GameMode->SaveRunCheckpoint(EWHRunCheckpointType::FloorStart);
	}
}

void UWHRunState_Floor::SpawnStartFeature(ADungeonRoomBase* StartRoom) const
{
	const AWHGameState* GS = GetGameState();
	const int32 Floor = GS->GetCurrentFloor();

	// 2층부터 = 확률(시드)로 비밀상인. RoomSet과 무관하게 시작 방에만.
	// 원소 선택 봉인: 1층 원소 선택 화톳불(Config->ElementSelectBonfireClass)은 두지 않는다. 원소는 영웅 정의의 고정 원소로 정해진다.
	TSubclassOf<AActor> FeatureClass;
	if (Floor > 1 && Config->StartRoomMerchantClass && GS->MakeRunStream(TEXT("StartMerchant"), Floor).FRand() < Config->StartRoomMerchantChance)
	{
		FeatureClass = Config->StartRoomMerchantClass;
	}
	if (!FeatureClass)
	{
		return;
	}

	// 자리가 없으면 플레이어가 서는 방 가운데를 피해 안쪽으로 방 깊이의 1/4
	const TArray<UWHRoomSpotComponent*> Spots = UWHRoomSpotComponent::FindSpots(StartRoom, EWHRoomSpotType::StartFeature);
	const FTransform Center = GetRoomCenter(StartRoom);
	const FTransform FeatureTransform = Spots.Num() > 0
		? Spots[0]->GetComponentTransform()
		: FTransform(Center.GetRotation(), Center.TransformPosition(FVector(StartRoom->RoomDimensions.Depth * 0.25f, 0.f, 0.f)));

	// 피벗이 바닥에 닿는 소품이라 겹침 보정 없이 그 자리 그대로
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Feature = StartRoom->GetWorld()->SpawnActor<AActor>(FeatureClass, FeatureTransform, Params);

	// 다음 층 생성 때 시작 방과 함께 사라지게
	if (UWHRoomComponent* Room = StartRoom->FindComponentByClass<UWHRoomComponent>())
	{
		Room->AddRoomActor(Feature);
	}
	UE_LOG(LogTemp, Log, TEXT("[WHRunState_Floor] Start room feature: %s"), *GetNameSafe(Feature));
}

void UWHRunState_Floor::SpawnStarterCorpse(ADungeonRoomBase* StartRoom) const
{
	const AWHGameState* GS = GetGameState();
	const AWHGameMode* GameMode = GS->GetWorld()->GetAuthGameMode<AWHGameMode>();
	if (GS->GetCurrentFloor() != 1 || !Config->StarterCorpseClass || (GameMode && GameMode->IsResumedRun()))
	{
		return;
	}

	// 자리가 없으면 화톳불(안쪽 1/4) 옆, 플레이어가 서는 방 가운데를 피해 옆으로 방 폭의 1/4
	const TArray<UWHRoomSpotComponent*> Spots = UWHRoomSpotComponent::FindSpots(StartRoom, EWHRoomSpotType::StarterCorpse);
	const FTransform Center = GetRoomCenter(StartRoom);
	FTransform CorpseTransform = Spots.Num() > 0
		? Spots[0]->GetComponentTransform()
		: FTransform(Center.GetRotation(), Center.TransformPosition(FVector(StartRoom->RoomDimensions.Depth * 0.25f, StartRoom->RoomDimensions.Width * 0.25f, 0.f)));

	// 자리는 바닥, 캐릭터는 캡슐 가운데 기준
	const AWHMonsterCharacterBase* Defaults = Config->StarterCorpseClass->GetDefaultObject<AWHMonsterCharacterBase>();
	if (Defaults && Defaults->GetCapsuleComponent())
	{
		CorpseTransform.AddToTranslation(FVector(0.f, 0.f, Defaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f));
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWHMonsterCharacterBase* Corpse = StartRoom->GetWorld()->SpawnActor<AWHMonsterCharacterBase>(Config->StarterCorpseClass, CorpseTransform, Params);
	if (!Corpse)
	{
		return;
	}

	// 몬스터 기본 드롭 대신 보급 보상. 죽기 전에 넣어야 사망 태그가 기본 드롭으로 열지 않는다
	UWHLootComponent* Loot = Corpse->FindComponentByClass<UWHLootComponent>();
	if (!Loot)
    {
        Loot = NewObject<UWHLootComponent>(Corpse);
        Corpse->AddInstanceComponent(Loot);
        Loot->RegisterComponent();
    }
    if (!Loot->ActivateLootFromProfile(Config->StarterCorpseLootProfile))
	{
		UE_LOG(LogTemp, Error, TEXT("[WHRunState_Floor] Starter corpse %s has no valid loot (profile %s)"),
			*GetNameSafe(Corpse), *Config->StarterCorpseLootProfile.RowName.ToString());
	}
	Corpse->BecomeCorpse();

	// 다음 층 생성 때 시작 방과 함께 사라지게
	if (UWHRoomComponent* Room = StartRoom->FindComponentByClass<UWHRoomComponent>())
	{
		Room->AddRoomActor(Corpse);
	}
	UE_LOG(LogTemp, Log, TEXT("[WHRunState_Floor] Starter corpse: %s"), *GetNameSafe(Corpse));
}

bool UWHRunState_Floor::PlacePlayerAtSpot(ACharacter* Character, const ADungeonRoomBase* StartRoom, int32 Index) const
{
	if (!Character || !StartRoom)
	{
		return false;
	}
	const TArray<UWHRoomSpotComponent*> Spots = UWHRoomSpotComponent::FindSpots(StartRoom, EWHRoomSpotType::PlayerSpot);
	const FTransform Center = GetRoomCenter(StartRoom);
	const FTransform Spot = Spots.IsValidIndex(Index) ? Spots[Index]->GetComponentTransform()
		: FTransform(Center.GetRotation(), Center.TransformPosition(FVector(0.f, UWHRoomProgression::GetSideOffset(Index), 0.f)));
	const FRotator Facing(0.f, Spot.Rotator().Yaw, 0.f);
	const FVector Location = Spot.GetLocation() + FVector(0.f, 0.f, Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const bool bPlaced = Character->TeleportTo(Location, Facing, false, true);
	if (APlayerController* PC = Cast<APlayerController>(Character->GetController()))
	{
		PC->ClientSetRotation(Facing);
	}
	return bPlaced;
}

void UWHRunState_Floor::MovePlayersToStartRoom(const ADungeonRoomBase* StartRoom)
{
	PendingStartRoomPlayers.Reset();
	int32 Index = 0;
	for (APlayerState* PS : GetGameState()->PlayerArray)
	{
		ACharacter* Character = PS ? Cast<ACharacter>(PS->GetPawn()) : nullptr;
		if (Character)
		{
			PlacePlayerAtSpot(Character, StartRoom, Index);
		}
		else if (PS)
		{
			PendingStartRoomPlayers.Add(PS, Index);
		}
		++Index;
	}

	UE_LOG(LogTemp, Log, TEXT("[WHRunState_Floor] Moved %d player(s) to start room %s"), Index, *GetNameSafe(StartRoom));
}

void UWHRunState_Floor::PlaceLatePlayer(AController* Player)
{
	APlayerState* PS = Player ? Player->PlayerState : nullptr;
	ACharacter* Character = Player ? Cast<ACharacter>(Player->GetPawn()) : nullptr;
	const int32* Index = PS ? PendingStartRoomPlayers.Find(PS) : nullptr;
	const ADungeonRoomBase* StartRoom = Generator.IsValid() ? Generator->GetStartRoom() : nullptr;
	if (Index && PlacePlayerAtSpot(Character, StartRoom, *Index))
	{
		PendingStartRoomPlayers.Remove(PS);
	}
}

void UWHRunState_Floor::SetPlayersInTransit(bool bInTransit)
{
	bPlayersInTransit = bInTransit;
	const AWHGameState* GS = GetGameState();
	const FWHRegionConfig* Region = Config ? Config->GetRegionForFloor(GS->GetCurrentFloor()) : nullptr;

	for (FConstPlayerControllerIterator It = GS->GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* PC = It->Get())
		{
			// 암전은 로딩화면이 뜨기 전 빈틈을 메우고, 먼저 풀려도 로딩화면이 화면을 가린다
			AWHPlayerController* WHPC = Cast<AWHPlayerController>(PC);
			if (bInTransit)
			{
				PC->ClientSetCameraFade(true, FColor::Black, FVector2D(1.f, 1.f), 0.f, false, true);
				if (WHPC)
				{
					WHPC->Client_ShowFloorLoading(GS->GetCurrentFloor(),
						Region ? Region->RegionName : FText::GetEmpty(), Config ? Config->GetFloorLore(GS->GetCurrentFloor()) : FText::GetEmpty());
				}
			}
			else
			{
				PC->ClientSetCameraFade(false);
				if (WHPC)
				{
					WHPC->Client_HideFloorLoading();
				}
			}
		}
	}

	// 맵에 들어오자마자 만든 층(1층)은 레벨 로딩화면이 덮고 있었다 — 층이 준비됐으니 이제 걷는다 (이미 걷혔으면 무시됨)
	if (!bInTransit)
	{
		if (AWHGameMode* GameMode = GS->GetWorld()->GetAuthGameMode<AWHGameMode>())
		{
			GameMode->ReleaseLoadingScreens();
		}
	}

	for (APlayerState* PS : GS->PlayerArray)
	{
		ACharacter* Character = PS ? Cast<ACharacter>(PS->GetPawn()) : nullptr;
		if (!Character)
		{
			continue;
		}

		Character->SetActorHiddenInGame(bInTransit);
		Character->SetActorEnableCollision(!bInTransit);
		if (bInTransit)
		{
			Character->GetCharacterMovement()->DisableMovement();
		}
		else
		{
			Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		}
	}
}

void UWHRunState_Floor::SetMoveInputBlocked(bool bBlocked)
{
	bMoveInputBlocked = bBlocked;
	for (FConstPlayerControllerIterator It = GetGameState()->GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* PC = It->Get())
		{
			PC->ClientIgnoreMoveInput(bBlocked);
		}
	}
}

void UWHRunState_Floor::PlayCutsceneForAll(EWHBonfireCutsceneType Type, const TSoftObjectPtr<ULevelSequence>& Sequence, const FTransform& Origin) const
{
	if (Sequence.IsNull())
	{
		return;
	}

	for (FConstPlayerControllerIterator It = GetGameState()->GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AWHPlayerController* PC = Cast<AWHPlayerController>(It->Get()))
		{
			PC->Client_PlayCutscene(Type, Sequence, Origin);
		}
	}
}

void UWHRunState_Floor::RefreshPayload()
{
	if (UWHRunStateManagerComponent* Manager = GetStateManager())
	{
		Manager->RefreshCurrentPhasePayload();
	}
}

void UWHRunState_Floor::GetReplicatedPayload(FWHRunPhasePayloadStruct& OutPayload) const
{
	OutPayload.bFloorCleared = bFloorCleared;
	OutPayload.RoomAdvanceEndTimeSeconds = Progression ? Progression->GetAdvanceEndTimeSeconds() : -1.0f;
}

void UWHRunState_Floor::OnBossDefeated(AActor* Boss)
{
	MarkCleared();
}

void UWHRunState_Floor::OnStageCleared()
{
	MarkCleared();
}

void UWHRunState_Floor::MarkCleared()
{
	if (bFloorCleared)
	{
		return;
	}
	bFloorCleared = true;
	RefreshPayload();
}

void UWHRunState_Floor::OnBonfireRoomEntered(APlayerState* Player, AWHBonfire* Bonfire)
{
	// 방에 들어온 것 자체가 클리어 판정. 관전 중인 사망자는 제외.
	const AWHCharacter* Character = Player ? Cast<AWHCharacter>(Player->GetPawn()) : nullptr;
	if (!Character || Character->IsDead())
	{
		return;
	}

	UWHRunStateManagerComponent* Manager = GetStateManager();
	TransitionTo(UWHRunState_Bonfire::StaticClass());

	// 부활 위치 기준 = 방에 처음 들어온 사람
	if (UWHRunState_Bonfire* BonfireState = Manager ? Cast<UWHRunState_Bonfire>(Manager->GetCurrentStateInstance()) : nullptr)
	{
		BonfireState->BeginRoom(Character, Bonfire);
	}
}

void UWHRunState_Floor::OnPlayerDied(APlayerState* Player, APawn* DeadPawn)
{
	TryEndRunOnWipe();
}

void UWHRunState_Floor::OnPlayerLeft()
{
	// 마지막 생존자가 나가면 남은 사망자는 부활할 길이 없다
	if (TryEndRunOnWipe())
	{
		return;
	}

	// 시작 방 응답을 기다리던 중이면 나간 사람 없이 다시 판정
	TryFinishFloorTransition();
}
