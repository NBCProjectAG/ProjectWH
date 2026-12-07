#include "WHPlayerController.h"
#include "WHGameUserSettings.h"
#include "WHGameMode.h"
#include "Loading/WHLoadingSubsystem.h"
#include "Session/WHSessionSubsystem.h"
#include "SaveGame/WHRunSaveSubsystem.h"
#include "DefaultLevelSequenceInstanceData.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "WH/UI/Core/WHUIManagerSubsystem.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GridInventoryUIComponent.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "WH/Tutorial/WHTutorialGameMode.h"
#include "WH/UI/Core/WHUISettings.h"
#include "UObject/ConstructorHelpers.h"
#include "WH/Item/UI/RelicUI/WHRelicStorageWidget.h"
#include "WH/UI/Widgets/WHCharacterInfoWidget.h"
#include "WH/Record/WHRecordSubsystem.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Core/Session/WHSessionTypes.h"
#include "WH/PCG/WHRoomComponent.h"
#include "Net/UnrealNetwork.h"
#include "Kismet/GameplayStatics.h"
#include "WH/Combat/WHCombatSettings.h"
#include "WH/World/WHHubEnvironmentTransition.h"

void AWHPlayerController::Client_BeginHubEnvironmentFade_Implementation(
	AWHHubEnvironmentTransition* Transition, uint32 Sequence, bool bRuined)
{
	if (IsValid(Transition))
	{
		Transition->BeginRemotePlayerFade(*this, Sequence, bRuined);
	}
}

void AWHPlayerController::Server_ConfirmHubEnvironmentFade_Implementation(
	AWHHubEnvironmentTransition* Transition, uint32 Sequence)
{
	if (IsValid(Transition))
	{
		Transition->ConfirmRemotePlayerFade(*this, Sequence);
	}
}

void AWHPlayerController::Client_RevealHubEnvironment_Implementation(
	AWHHubEnvironmentTransition* Transition, uint32 Sequence, bool bRuined)
{
	if (IsValid(Transition))
	{
		Transition->WaitForRemotePlayerReveal(*this, Sequence, bRuined);
	}
}

void AWHPlayerController::Server_ConfirmHubEnvironmentReady_Implementation(
	AWHHubEnvironmentTransition* Transition, uint32 Sequence)
{
	if (IsValid(Transition))
	{
		Transition->ConfirmRemotePlayerReady(*this, Sequence);
	}
}

AWHPlayerController::AWHPlayerController()
{
	bShowMouseCursor = false;

	static ConstructorHelpers::FObjectFinder<UInputAction> InventoryAction(TEXT("/Game/WH/Input/Action/IA_Inventory.IA_Inventory"));
	RelicStorageAction = InventoryAction.Object;
}

void AWHPlayerController::BuildInputStack(TArray<UInputComponent*>& InputStack)
{
	const UWHLoadingSubsystem* Loading = GetGameInstance() ? GetGameInstance()->GetSubsystem<UWHLoadingSubsystem>() : nullptr;
	const UWHUIManagerSubsystem* UIManager = GetLocalPlayer() ? GetLocalPlayer()->GetSubsystem<UWHUIManagerSubsystem>() : nullptr;
	if ((Loading && Loading->IsLoadingScreenActive()) || (UIManager && UIManager->IsFloorLoadingShown()))
	{
		return;
	}

	Super::BuildInputStack(InputStack);
}

void AWHPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	if (UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent); Input && RelicStorageAction)
	{
		Input->BindAction(RelicStorageAction, ETriggerEvent::Started, this, &ThisClass::ToggleRelicStorage);
	}
	const UInputAction* CharacterInfoAction = GetDefault<UWHUISettings>()->CharacterInfo.ToggleAction.LoadSynchronous();
	if (UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent); Input && CharacterInfoAction)
	{
		Input->BindAction(CharacterInfoAction, ETriggerEvent::Started, this, &ThisClass::ToggleCharacterInfo);
	}
}

void AWHPlayerController::ToggleRelicStorage()
{
	UWHRelicStorageWidget::Toggle(this);
}

void AWHPlayerController::ToggleCharacterInfo()
{
	UWHCharacterInfoWidget::Toggle(this);
}

bool AWHPlayerController::ToggleWindowByKey(const FKey& Key)
{
	const UEnhancedInputLocalPlayerSubsystem* InputSubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
	if (!InputSubsystem)
	{
		return false;
	}
	auto IsMapped = [InputSubsystem, &Key](const UInputAction* Action) { return Action && InputSubsystem->QueryKeysMappedToAction(Action).Contains(Key); };
	if (IsMapped(RelicStorageAction))
	{
		ToggleRelicStorage();
		return true;
	}
	if (IsMapped(GetDefault<UWHUISettings>()->CharacterInfo.ToggleAction.LoadSynchronous()))
	{
		ToggleCharacterInfo();
		return true;
	}
	return false;
}

void AWHPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		// 기존 인벤토리·장비 창(I·U) 봉인: 화면과 입력을 걷어 낸다. I는 유물 보관함, U는 캐릭터 정보 창이 쓴다
		if (UGridInventoryUIComponent* InventoryUI = FindComponentByClass<UGridInventoryUIComponent>())
		{
			InventoryUI->SetSuspended(true);
			InventoryUI->ShutdownUI();
		}

		FInputModeGameOnly InputMode;
		SetInputMode(InputMode);

		// 메인 화면을 거치지 않고 바로 들어온 경우(PIE)에도 저장된 음량이 걸리게
		if (UWHGameUserSettings* UserSettings = UWHGameUserSettings::Get())
		{
			UserSettings->ApplyAudioVolumes(this);
		}

		if (UWHUIManagerSubsystem* UIManager = ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(GetLocalPlayer()))
		{
			UIManager->ShowBaseScreenAfterLoading(EWHUIBaseScreenType::InGame);
		}

		if (UWHLoadingSubsystem* LoadingSubsystem = GetGameInstance()->GetSubsystem<UWHLoadingSubsystem>())
		{
			LoadingSubsystem->NotifyLocalPlayerControllerReady(this);
		}
	}
}

void AWHPlayerController::RequestUseQuickSlot()
{
	if (!IsLocalController())
	{
		return;
	}

	OnQuickSlotItemUsed.Broadcast();
}

void AWHPlayerController::RequestOpenQuickSlotMenu()
{
	if (!IsLocalController())
	{
		return;
	}

	OnQuickSlotMenuRequested.Broadcast();
}

void AWHPlayerController::RequestNextQuickSlot()
{
	if (!IsLocalController())
	{
		return;
	}

	OnQuickSlotNextRequested.Broadcast();
}

void AWHPlayerController::Server_NotifyLoadingComplete_Implementation()
{
	if (AWHGameMode* WHGameMode = GetWorld()->GetAuthGameMode<AWHGameMode>())
	{
		WHGameMode->NotifyPlayerLoaded(this);
	}
}

void AWHPlayerController::Client_NotifyAllPeersReady_Implementation()
{
	if (UWHLoadingSubsystem* LoadingSubsystem = GetGameInstance()->GetSubsystem<UWHLoadingSubsystem>())
	{
		LoadingSubsystem->NotifyAllPeersReady();
	}
}

void AWHPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AWHPlayerController, FloorStartRoom, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWHPlayerController, ActiveTorchRoom, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWHPlayerController, StartedCandelabraRoom, COND_OwnerOnly);
}

void AWHPlayerController::MarkCandelabraRoomStarted(AActor* Room)
{
	if (!HasAuthority() || StartedCandelabraRoom == Room)
	{
		return;
	}
	StartedCandelabraRoom = Room;
	if (IsLocalController())
	{
		OnRep_StartedCandelabraRoom();
	}
	ForceNetUpdate();
}

void AWHPlayerController::OnRep_StartedCandelabraRoom()
{
	if (IsValid(ActiveTorchRoom) && ActiveTorchRoom == StartedCandelabraRoom)
	{
		UWHRoomComponent::SetCaveTorchEffectsActive(ActiveTorchRoom, true, true);
	}
}

void AWHPlayerController::SetActiveTorchRoom(AActor* Room)
{
	if (!HasAuthority() || ActiveTorchRoom == Room)
	{
		return;
	}

	ActiveTorchRoom = Room;
	if (IsLocalController())
	{
		OnRep_ActiveTorchRoom();
	}
	ForceNetUpdate();
}

void AWHPlayerController::OnRep_ActiveTorchRoom()
{
	if (AActor* PreviousRoom = LocallyActiveTorchRoom.Get())
	{
		if (PreviousRoom != ActiveTorchRoom)
		{
			UWHRoomComponent::SetCaveTorchEffectsActive(PreviousRoom, false);
		}
	}
	if (IsValid(ActiveTorchRoom))
	{
		UWHRoomComponent::SetCaveTorchEffectsActive(ActiveTorchRoom, true,
			ActiveTorchRoom == StartedCandelabraRoom);
	}
	LocallyActiveTorchRoom = ActiveTorchRoom;
}

void AWHPlayerController::SetFloorStartRoom(AActor* StartRoom)
{
	FloorStartRoom = StartRoom;

	// 서버에서 조종하는 로컬 플레이어(리슨/스탠드얼론)는 OnRep이 없고 방도 이미 있다
	if (IsLocalController())
	{
		OnRep_FloorStartRoom();
	}
}

void AWHPlayerController::OnRep_FloorStartRoom()
{
	if (FloorStartRoom)
	{
		Server_NotifyFloorReady(FloorStartRoom);
	}
}

void AWHPlayerController::Server_NotifyFloorReady_Implementation(AActor* StartRoom)
{
	if (AWHGameMode* WHGameMode = GetWorld()->GetAuthGameMode<AWHGameMode>())
	{
		WHGameMode->NotifyFloorReady(this, StartRoom);
	}
}

void AWHPlayerController::Server_AbandonRun_Implementation()
{
	if (AWHGameMode* WHGameMode = GetWorld()->GetAuthGameMode<AWHGameMode>())
	{
		UE_LOG(LogTemp, Log, TEXT("[WHPlayerController] Run abandoned from the pause menu"));
		WHGameMode->ClearRunCheckpoint();
	}
}

void AWHPlayerController::Server_SpectateNextTarget_Implementation()
{
	if (AWHGameMode* WHGameMode = GetWorld()->GetAuthGameMode<AWHGameMode>())
	{
		WHGameMode->CycleSpectateTarget(this);
	}
}

void AWHPlayerController::Client_PlayBonfireCutscene_Implementation(EWHBonfireCutsceneType Type, AWHBonfire* Bonfire)
{
	// 옵션을 끈 사람은 AWHCharacter::Multicast_OnRevive의 제자리 역 디졸브만 본다
	if (Type == EWHBonfireCutsceneType::Revive && !bShowReviveCutscene)
	{
		return;
	}

	// 시퀀스는 화톳불 기준으로 만든다 — 방마다 같은 시퀀스를 재사용
	if (Bonfire)
	{
		PlayCutscene(Type, Bonfire->GetCutsceneSequence(Type), Bonfire->GetActorTransform());
	}
}

void AWHPlayerController::Client_ShowCombatText_Implementation(FVector_NetQuantize Location, int32 Amount, EWHCombatTextType Type, FGameplayTag HitSoundTag)
{
	FWHCombatTextMessageStruct Message;
	Message.Location = Location;
	Message.Amount = Amount;
	Message.Type = Type;
	WHMessageTags::Broadcast(this, WHMessageTags::Combat_TextShown, Message);

	if (Type == EWHCombatTextType::DamageDealt || Type == EWHCombatTextType::CriticalDealt)
	{
		FWHLoadedHitSoundsStruct* Loaded = LoadedHitSounds.Find(HitSoundTag);
		if (!Loaded)
		{
			Loaded = &LoadedHitSounds.Add(HitSoundTag);
			const UWHCombatSettings* Settings = GetDefault<UWHCombatSettings>();
			if (const FWHHitSoundSetStruct* Set = Settings->HitSounds.Find(HitSoundTag))
			{
				for (const TSoftObjectPtr<USoundBase>& Sound : Set->Sounds)
				{
					if (USoundBase* LoadedSound = Sound.LoadSynchronous())
					{
						Loaded->Sounds.Add(LoadedSound);
					}
				}
			}
			if (Loaded->Sounds.IsEmpty())
			{
				Loaded->Sounds.Add(Settings->HitDealtSound.LoadSynchronous());
			}
		}
		UGameplayStatics::PlaySound2D(this, Loaded->Sounds[FMath::RandRange(0, Loaded->Sounds.Num() - 1)]);
	}
}

void AWHPlayerController::Client_UpdateTutorialProgress_Implementation(const FWHTutorialProgressStruct& Progress)
{
	TutorialProgress = Progress;
	AddTutorialInput();
	WHMessageTags::Broadcast(this, WHMessageTags::Tutorial_ProgressChanged, Progress);
}

void AWHPlayerController::ClientRestart_Implementation(APawn* NewPawn)
{
	Super::ClientRestart_Implementation(NewPawn);

	if (TutorialProgress.IsValid())
	{
		AddTutorialInput();
	}
}

void AWHPlayerController::AddTutorialInput()
{
	if (!IsLocalController())
	{
		return;
	}

	const FWHTutorialSettingsStruct& Settings = GetDefault<UWHUISettings>()->Tutorial;
	UInputMappingContext* Context = Settings.InputContext.LoadSynchronous();
	UInputAction* ExitAction = Settings.ExitAction.LoadSynchronous();
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent);
	UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
	if (!Context || !ExitAction || !Input || !Subsystem)
	{
		return;
	}

	if (!Subsystem->HasMappingContext(Context))
	{
		Subsystem->AddMappingContext(Context, Settings.InputPriority);
	}
	if (!bTutorialExitBound)
	{
		Input->BindAction(ExitAction, ETriggerEvent::Started, this, &ThisClass::RequestFinishTutorial);
		bTutorialExitBound = true;
	}
}

void AWHPlayerController::RequestFinishTutorial()
{
	if (TutorialProgress.IsValid())
	{
		Server_RequestFinishTutorial();
	}
}

void AWHPlayerController::Server_RequestFinishTutorial_Implementation()
{
	if (AWHTutorialGameMode* GameMode = GetWorld()->GetAuthGameMode<AWHTutorialGameMode>())
	{
		GameMode->FinishTutorialAndTravelToHub();
	}
}

void AWHPlayerController::Client_ReceiveRunResult_Implementation(const FWHRunResultStruct& Result)
{
	UE_LOG(LogTemp, Log, TEXT("[WHRecord] Result received (%d players)"), Result.Party.Num());
	if (UWHRecordSubsystem* Records = UWHRecordSubsystem::Get(this))
	{
		// 결과 화면은 기록 서브시스템이 보내는 Message.Record.ResultReady로 열린다 (RunResult 뷰모델)
		Records->HandleRunResult(Result);
	}
}

void AWHPlayerController::Client_OpenRecordArchive_Implementation(AActor* Keeper)
{
	FWHRecordArchiveOpenedMessageStruct Message;
	Message.Keeper = Keeper;
	WHMessageTags::Broadcast(this, WHMessageTags::Record_ArchiveOpened, Message);
}

void AWHPlayerController::Client_OpenPartyBoard_Implementation()
{
	FWHPartyBoardOpenedMessageStruct Message;
	WHMessageTags::Broadcast(this, WHMessageTags::Party_BoardOpened, Message);
}

void AWHPlayerController::Client_ShowFloorLoading_Implementation(int32 Floor, const FText& RegionName, const FText& Lore)
{
	if (UWHUIManagerSubsystem* UIManager = ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(GetLocalPlayer()))
	{
		UIManager->ShowFloorLoading(Floor, RegionName, Lore);
	}
}

void AWHPlayerController::Client_HideFloorLoading_Implementation()
{
	if (UWHUIManagerSubsystem* UIManager = ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(GetLocalPlayer()))
	{
		UIManager->HideFloorLoading();
	}
}

void AWHPlayerController::Client_PlayCutscene_Implementation(EWHBonfireCutsceneType Type, const TSoftObjectPtr<ULevelSequence>& Sequence, const FTransform& Origin)
{
	PlayCutscene(Type, Sequence.LoadSynchronous(), Origin);
}

void AWHPlayerController::PlayCutscene(EWHBonfireCutsceneType Type, ULevelSequence* Sequence, const FTransform& Origin)
{
	if (!Sequence)
	{
		return;
	}

	// 앞 컷신(부활 중 붕괴 등)은 끝낸다
	SkipCutscene();

	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bDisableMovementInput = true;
	Settings.bDisableLookAtInput = true;

	ALevelSequenceActor* SequenceActor = nullptr;
	CutscenePlayer = ULevelSequencePlayer::CreateLevelSequencePlayer(GetWorld(), Sequence, Settings, SequenceActor);
	CutsceneActor = SequenceActor;
	if (!CutscenePlayer)
	{
		return;
	}

	if (CutsceneActor)
	{
		CutsceneActor->bOverrideInstanceData = true;
		if (UDefaultLevelSequenceInstanceData* InstanceData = Cast<UDefaultLevelSequenceInstanceData>(CutsceneActor->DefaultInstanceData))
		{
			InstanceData->TransformOrigin = Origin;
		}
	}

	CurrentCutsceneType = Type;
	UE_LOG(LogTemp, Log, TEXT("[WHCutscene] %s play %s"), *GetNameSafe(this), *UEnum::GetValueAsString(Type));
	CutscenePlayer->OnFinished.AddDynamic(this, &AWHPlayerController::HandleCutsceneFinished);
	OnCutsceneStarted.Broadcast(Type);
	CutscenePlayer->Play();
}

void AWHPlayerController::SkipCutscene()
{
	if (CutscenePlayer)
	{
		CutscenePlayer->GoToEndAndStop();
		HandleCutsceneFinished();
	}
}

void AWHPlayerController::HandleCutsceneFinished()
{
	if (!CutscenePlayer)
	{
		return;
	}

	CutscenePlayer->OnFinished.RemoveAll(this);
	CutscenePlayer = nullptr;
	if (CutsceneActor)
	{
		CutsceneActor->Destroy();
		CutsceneActor = nullptr;
	}
	UE_LOG(LogTemp, Log, TEXT("[WHCutscene] %s finished %s"), *GetNameSafe(this), *UEnum::GetValueAsString(CurrentCutsceneType));
	OnCutsceneFinished.Broadcast(CurrentCutsceneType);
}

void AWHPlayerController::SetShowReviveCutscene(bool bShow)
{
	bShowReviveCutscene = bShow;
	SaveConfig();
}

void AWHPlayerController::Debug_TravelToRunServer(const FString& URL)
{
	TArray<FString> URLs;
	URL.ParseIntoArray(URLs, TEXT("|"));
	if (UWHSessionSubsystem* SessionSubsystem = GetGameInstance()->GetSubsystem<UWHSessionSubsystem>())
	{
		SessionSubsystem->TravelToRunServer(URLs);
	}
}

void AWHPlayerController::Debug_ResumeRun()
{
	UWHRunSaveSubsystem* RunSave = GetGameInstance()->GetSubsystem<UWHRunSaveSubsystem>();
	if (!RunSave || !RunSave->ResumeSuspendedRun())
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHPlayerController] No suspended run to resume"));
	}
}
