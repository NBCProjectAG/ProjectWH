#include "WHTutorialGameMode.h"
#include "Engine/DataTable.h"
#include "EngineUtils.h"
#include "Engine/AssetManager.h"
#include "Kismet/GameplayStatics.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Interaction/WHBonfire.h"
#include "WH/Interaction/WHPeaceCorridorOrb.h"
#include "WH/Interaction/WHTreasureChest.h"
#include "WH/Interaction/WHLootComponent.h"
#include "TimerManager.h"
#include "WH/AbilitySystem/Component/WHAugmentComponent.h"
#include "GameFramework/GameStateBase.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Characters/WHHeroData.h"
#include "WH/Combat/WHCombatMessageTypes.h"
#include "WH/Core/WHPlayerController.h"
#include "WH/Core/WHPlayerState.h"
#include "WH/Core/Flow/WHFrontendFlowSubsystem.h"
#include "WH/Core/Message/WHMessageTags.h"

AWHTutorialGameMode::AWHTutorialGameMode()
{
	PlayerControllerClass = AWHPlayerController::StaticClass();
	PlayerStateClass = AWHPlayerState::StaticClass();
	DefaultPawnClass = AWHCharacter::StaticClass();
}

void AWHTutorialGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	// BP_WHTutorialGameMode currently inherits the bare C++ PlayerState. The
	// gameplay blueprint owns the inventory and relic components used here.
	UClass* GameplayPlayerState = LoadClass<AWHPlayerState>(nullptr,
		TEXT("/Game/WH/Core/GameSystem/BP_WHPlayerState.BP_WHPlayerState_C"));
	if (GameplayPlayerState)
	{
		PlayerStateClass = GameplayPlayerState;
	}
	else
	{
		UE_LOG(LogGameMode, Error, TEXT("[WHTutorialGameMode] BP_WHPlayerState could not be loaded"));
	}
}

void AWHTutorialGameMode::BeginPlay()
{
	Super::BeginPlay();
	EnsureStarted();
}

void AWHTutorialGameMode::RecordPlacedEnemies()
{
	if (bEnemiesRecorded)
	{
		return;
	}
	bEnemiesRecorded = true;

	TArray<AActor*> Placed;
	for (TActorIterator<AWHMonsterCharacterBase> It(GetWorld()); It; ++It)
	{
		Placed.Add(*It);
	}
	for (AActor* Actor : Placed)
	{
		Enemies.Add({ nullptr, Actor->GetClass(), Actor->GetActorTransform(), Actor->Tags.IsEmpty() ? NAME_None : Actor->Tags[0] });
		Actor->Destroy();
	}
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		MonsterDiedListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			WHMessageTags::Combat_MonsterDied, this, &ThisClass::HandleMonsterDied);
	}
}

void AWHTutorialGameMode::RecordPlacedAugmentBonfire()
{
	if (bAugmentBonfireRecorded)
	{
		return;
	}
	bAugmentBonfireRecorded = true;

	for (TActorIterator<AWHBonfire> It(GetWorld()); It; ++It)
	{
		AWHBonfire* Bonfire = *It;
		// 에디터의 Actor Label은 패키징 시 빠질 수 있어 맵에서 확인한 오브젝트 이름도 함께 본다.
		if (Bonfire && (Bonfire->GetActorNameOrLabel() == TEXT("BP_WHBonfire")
			|| Bonfire->GetName() == TEXT("BP_WHBonfire_C_2")))
		{
			AugmentBonfireClass = Bonfire->GetClass();
			AugmentBonfireTransform = Bonfire->GetActorTransform();
			Bonfire->Destroy();
			break;
		}
	}
}

void AWHTutorialGameMode::ApplyAugmentBonfire()
{
	if (IsAugmentSelectionStep())
	{
		if (!ActiveAugmentBonfire.IsValid() && AugmentBonfireClass)
		{
			FActorSpawnParameters SpawnInfo;
			SpawnInfo.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
			ActiveAugmentBonfire = GetWorld()->SpawnActor<AWHBonfire>(AugmentBonfireClass, AugmentBonfireTransform, SpawnInfo);
		}
	}
	else if (AWHBonfire* Bonfire = ActiveAugmentBonfire.Get())
	{
		Bonfire->Destroy();
		ActiveAugmentBonfire.Reset();
	}
}

void AWHTutorialGameMode::RecordPlacedLessonActors()
{
	for (TActorIterator<AWHPeaceCorridorOrb> It(GetWorld()); It; ++It)
	{
		AWHPeaceCorridorOrb* Orb = *It;
		if (Orb && Orb->ActorHasTag(TEXT("TutorialHealingOrb")))
		{
			HealingOrbClass = Orb->GetClass();
			HealingOrbTransform = Orb->GetActorTransform();
			Orb->Destroy();
			break;
		}
	}
	for (TActorIterator<AWHTreasureChest> It(GetWorld()); It; ++It)
	{
		AWHTreasureChest* Chest = *It;
		if (Chest && Chest->ActorHasTag(TEXT("TutorialRelicChest")))
		{
			ChestClass = Chest->GetClass();
			ChestTransform = Chest->GetActorTransform();
			ChestBaseMesh = Chest->GetBaseMeshAsset();
			ChestLidMesh = Chest->GetLidMeshAsset();
			Chest->Destroy();
			break;
		}
	}
}

void AWHTutorialGameMode::ApplyLessonActor()
{
	if (AWHPeaceCorridorOrb* Orb = ActiveHealingOrb.Get())
	{
		Orb->Destroy();
		ActiveHealingOrb.Reset();
	}
	if (AWHTreasureChest* Chest = ActiveChest.Get())
	{
		Chest->Destroy();
		ActiveChest.Reset();
	}

	if (!Steps.IsValidIndex(CurrentIndex))
	{
		return;
	}

	const EWHTutorialObjectiveType Objective = Steps[CurrentIndex].Objective;
	if (Objective == EWHTutorialObjectiveType::HealingOrbUsed)
	{
		if (HealingOrbClass)
		{
			FActorSpawnParameters SpawnInfo;
			SpawnInfo.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ActiveHealingOrb = GetWorld()->SpawnActor<AWHPeaceCorridorOrb>(HealingOrbClass, HealingOrbTransform, SpawnInfo);
		}
	}
	else if (Objective == EWHTutorialObjectiveType::ChestRelicAcquired)
	{
		UDataTable* LootTable = LoadObject<UDataTable>(nullptr,
			TEXT("/Game/WH/Item/Data/DataTable/DT_WHTreasureChest.DT_WHTreasureChest"));
		if (!ChestClass || !LootTable)
		{
			return;
		}
		FDataTableRowHandle Profile;
		Profile.DataTable = LootTable;
		Profile.RowName = TEXT("Tutorial_RelicChest");
		if (!LootTable->FindRow<FWHLootTableRowStruct>(Profile.RowName, TEXT("TutorialChest"), false))
		{
			return;
		}
		AWHTreasureChest* Chest = GetWorld()->SpawnActorDeferred<AWHTreasureChest>(
			ChestClass, ChestTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Chest)
		{
			Chest->ConfigureHingedVisuals(ChestBaseMesh, ChestLidMesh);
			if (Chest->ConfigureEscortLootProfile(Profile))
			{
				UGameplayStatics::FinishSpawningActor(Chest, ChestTransform);
				ActiveChest = Chest;
			}
			else
			{
				Chest->Destroy();
			}
		}
	}
}

void AWHTutorialGameMode::ApplyEnemyGroup(FName Group)
{
	ActiveEnemyGroup = Group;
	for (FTutorialEnemy& Enemy : Enemies)
	{
		const bool bWanted = !Group.IsNone() && Enemy.Group == Group;
		AActor* Actor = Enemy.Actor.Get();
		if (!bWanted && Actor)
		{
			Actor->Destroy();
			Enemy.Actor = nullptr;
		}
		else if (bWanted && !Actor)
		{
			SpawnEnemy(Enemy);
		}
	}
}

void AWHTutorialGameMode::SpawnEnemy(FTutorialEnemy& Enemy)
{
	FActorSpawnParameters SpawnInfo;
	SpawnInfo.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	Enemy.Actor = GetWorld()->SpawnActor<AActor>(Enemy.Class, Enemy.Transform, SpawnInfo);
}

void AWHTutorialGameMode::HandleMonsterDied(FGameplayTag Channel, const FWHMonsterDiedMessageStruct& Message)
{
	const int32 Index = Enemies.IndexOfByPredicate([&Message](const FTutorialEnemy& Enemy) { return Enemy.Actor.Get() == Message.Monster; });
	if (Index == INDEX_NONE)
	{
		return;
	}
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateUObject(this, &ThisClass::RespawnEnemy, Index),
		FMath::Max(EnemyRespawnSeconds, KINDA_SMALL_NUMBER), false);
}

void AWHTutorialGameMode::RespawnEnemy(int32 EnemyIndex)
{
	if (!Enemies.IsValidIndex(EnemyIndex))
	{
		return;
	}
	FTutorialEnemy& Enemy = Enemies[EnemyIndex];
	if (AActor* Corpse = Enemy.Actor.Get())
	{
		Corpse->Destroy();
	}
	Enemy.Actor = nullptr;

	// 그 사이 단계가 바뀌어 묶음이 들어갔으면 다시 살리지 않는다
	if (!ActiveEnemyGroup.IsNone() && Enemy.Group == ActiveEnemyGroup)
	{
		SpawnEnemy(Enemy);
	}
}

void AWHTutorialGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	MonsterDiedListener.Unregister();
	HitListener.Unregister();
	LockOnListener.Unregister();
	CollapseListener.Unregister();
	DashListener.Unregister();
	DodgeListener.Unregister();
	GetWorldTimerManager().ClearTimer(AdvanceTimer);
	GetWorldTimerManager().ClearTimer(ComboResetTimer);
	Super::EndPlay(EndPlayReason);
}

void AWHTutorialGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	Super::HandleStartingNewPlayer_Implementation(NewPlayer);

	// 플레이어가 BeginPlay보다 먼저 들어올 수 있다
	EnsureStarted();
	SendProgress(NewPlayer);
}

FString AWHTutorialGameMode::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal)
{
	if (AWHPlayerState* WHPS = NewPlayerController->GetPlayerState<AWHPlayerState>())
	{
		WHPS->SetHeroId(UWHHeroData::MakeValidHeroId(UGameplayStatics::ParseOption(Options, TEXT("Hero"))));
	}
	return Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);
}

const UWHHeroData* AWHTutorialGameMode::LoadHeroData(const AController* Controller) const
{
	const AWHPlayerState* WHPS = Controller ? Controller->GetPlayerState<AWHPlayerState>() : nullptr;
	if (!WHPS || !WHPS->GetHeroId().IsValid())
	{
		return nullptr;
	}

	// 대쉬·회피 몽타주(MotionData) 등 Game 번들. 맵을 바로 열면(PIE) 로딩 화면의 프리로드를 거치지 않으므로 여기서 마저 올린다
	if (const TSharedPtr<FStreamableHandle> Handle = UAssetManager::Get().LoadPrimaryAsset(WHPS->GetHeroId(), { UWHHeroData::GameBundle }))
	{
		Handle->WaitUntilComplete();
	}
	return UAssetManager::Get().GetPrimaryAssetObject<UWHHeroData>(WHPS->GetHeroId());
}

UClass* AWHTutorialGameMode::GetDefaultPawnClassForController_Implementation(AController* InController)
{
	if (const UWHHeroData* HeroData = LoadHeroData(InController))
	{
		if (UClass* PawnClass = HeroData->PawnClass.LoadSynchronous())
		{
			return PawnClass;
		}
	}
	return Super::GetDefaultPawnClassForController_Implementation(InController);
}

APawn* AWHTutorialGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform)
{
	const UWHHeroData* HeroData = LoadHeroData(NewPlayer);
	UClass* PawnClass = HeroData ? HeroData->PawnClass.LoadSynchronous() : nullptr;
	if (!PawnClass)
	{
		UE_LOG(LogGameMode, Warning, TEXT("[WHTutorialGameMode] Hero data or its PawnClass failed to load; hero stats will stay 0"));
		return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, SpawnTransform);
	}

	// 영웅 정의는 PossessedBy(능력치 초기화) 전에 들어가 있어야 한다 (AWHGameMode와 같은 방식)
	FActorSpawnParameters SpawnInfo;
	SpawnInfo.Instigator = GetInstigator();
	SpawnInfo.ObjectFlags |= RF_Transient;
	SpawnInfo.bDeferConstruction = true;
	AWHCharacter* Character = GetWorld()->SpawnActor<AWHCharacter>(PawnClass, SpawnTransform, SpawnInfo);
	if (!Character)
	{
		return nullptr;
	}
	Character->SetHeroData(HeroData);
	Character->FinishSpawning(SpawnTransform);
	return Character;
}

void AWHTutorialGameMode::FinishRestartPlayer(AController* NewPlayer, const FRotator& StartRotation)
{
	Super::FinishRestartPlayer(NewPlayer, StartRotation);

	// 증강 컴포넌트 BeginPlay 뒤에 고른다
	TWeakObjectPtr<AController> WeakPlayer = NewPlayer;
	GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, WeakPlayer]()
	{
		const AWHCharacter* Character = WeakPlayer.IsValid() ? Cast<AWHCharacter>(WeakPlayer->GetPawn()) : nullptr;
		const AWHPlayerState* WHPS = WeakPlayer.IsValid() ? WeakPlayer->GetPlayerState<AWHPlayerState>() : nullptr;
		if (Character && Character->GetAugmentComponent() && WHPS && WHPS->GetStartingElement().IsNone())
		{
			Character->GetAugmentComponent()->RequestSelectStartingElement(StartingElement);
		}
	}));
}

void AWHTutorialGameMode::EnsureStarted()
{
	if (CurrentIndex != INDEX_NONE)
	{
		return;
	}

	Steps.Reset();
	if (StepTable)
	{
		for (const FName& RowName : StepTable->GetRowNames())
		{
			if (const FWHTutorialStepStruct* Row = StepTable->FindRow<FWHTutorialStepStruct>(RowName, TEXT("WHTutorial")))
			{
				Steps.Add(*Row);
			}
		}
	}
	if (Steps.IsEmpty())
	{
		UE_LOG(LogGameMode, Warning, TEXT("[WHTutorialGameMode] StepTable is empty or not set"));
		return;
	}

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem& Messages = UGameplayMessageSubsystem::Get(this);
		HitListener = Messages.RegisterListener(WHMessageTags::Combat_HitDealt, this, &ThisClass::HandleHitDealt);
		LockOnListener = Messages.RegisterListener(WHMessageTags::Combat_LockOnChanged, this, &ThisClass::HandleLockOnChanged);
		CollapseListener = Messages.RegisterListener(WHMessageTags::Combat_Collapsed, this, &ThisClass::HandleCollapsed);
		DashListener = Messages.RegisterListener(WHMessageTags::Combat_Dashed, this, &ThisClass::HandleDashed);
		DodgeListener = Messages.RegisterListener(WHMessageTags::Combat_PerfectDodged, this, &ThisClass::HandlePerfectDodged);
	}

	RecordPlacedEnemies();
	RecordPlacedAugmentBonfire();
	RecordPlacedLessonActors();
	StartStep(0);
}

void AWHTutorialGameMode::StartStep(int32 Index)
{
	GetWorldTimerManager().ClearTimer(ComboResetTimer);
	CurrentIndex = Index;
	Count = 0;
	bCompleted = false;
	LastCountTime = -1.0;
	ApplyEnemyGroup(Steps[Index].EnemyGroup);
	ApplyAugmentBonfire();
	ApplyLessonActor();
	SendProgress();
}

void AWHTutorialGameMode::AdvanceStep()
{
	if (Steps.IsValidIndex(CurrentIndex + 1))
	{
		StartStep(CurrentIndex + 1);
	}
}

void AWHTutorialGameMode::ResetCombo()
{
	if (!bCompleted && Count > 0)
	{
		Count = 0;
		SendProgress();
	}
}

void AWHTutorialGameMode::ReportObjective(EWHTutorialObjectiveType Type)
{
	if (!Steps.IsValidIndex(CurrentIndex) || bCompleted || Type == EWHTutorialObjectiveType::None)
	{
		return;
	}

	const FWHTutorialStepStruct& Step = Steps[CurrentIndex];
	if (Step.Objective != Type)
	{
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (LastCountTime >= 0.0 && Now - LastCountTime < HitMergeSeconds)
	{
		return;
	}
	LastCountTime = Now;

	Count = FMath::Min(Count + 1, Step.RequiredCount);
	if (Count >= Step.RequiredCount)
	{
		bCompleted = true;
		GetWorldTimerManager().ClearTimer(ComboResetTimer);
		GetWorldTimerManager().SetTimer(AdvanceTimer, this, &ThisClass::AdvanceStep, FMath::Max(CompletedHoldSeconds, KINDA_SMALL_NUMBER), false);
	}
	else if (Step.ComboResetSeconds > 0.f)
	{
		GetWorldTimerManager().SetTimer(ComboResetTimer, this, &ThisClass::ResetCombo, Step.ComboResetSeconds, false);
	}
	SendProgress();
}

void AWHTutorialGameMode::NotifyHealingOrbUsed(const AActor* Orb)
{
	if (Orb && Orb == ActiveHealingOrb.Get())
	{
		ReportObjective(EWHTutorialObjectiveType::HealingOrbUsed);
	}
}

void AWHTutorialGameMode::NotifyTutorialRelicAcquired(FName RelicId)
{
	static const TSet<FName> TutorialRelics = { TEXT("300026"), TEXT("300027"), TEXT("300028") };
	if (ActiveChest.IsValid() && ActiveChest->IsOpened() && TutorialRelics.Contains(RelicId)
		&& Steps.IsValidIndex(CurrentIndex)
		&& Steps[CurrentIndex].Objective == EWHTutorialObjectiveType::ChestRelicAcquired)
	{
		AcquiredTutorialRelicId = RelicId;
		ReportObjective(EWHTutorialObjectiveType::ChestRelicAcquired);
	}
}

void AWHTutorialGameMode::NotifyTutorialRelicEquipped(FName RelicId)
{
	if (!AcquiredTutorialRelicId.IsNone() && RelicId == AcquiredTutorialRelicId)
	{
		ReportObjective(EWHTutorialObjectiveType::TutorialRelicEquipped);
	}
}

bool AWHTutorialGameMode::IsAugmentSelectionStep() const
{
	return Steps.IsValidIndex(CurrentIndex)
		&& !bCompleted
		&& Steps[CurrentIndex].Objective == EWHTutorialObjectiveType::AugmentSelected;
}

void AWHTutorialGameMode::BeginAugmentSelection(APawn* InteractingPawn)
{
	if (!HasAuthority() || !IsAugmentSelectionStep())
	{
		return;
	}

	const AWHCharacter* Character = Cast<AWHCharacter>(InteractingPawn);
	UWHAugmentComponent* Augment = Character ? Character->GetAugmentComponent() : nullptr;
	const AGameStateBase* CurrentGameState = GetGameState<AGameStateBase>();
	if (!Augment || !CurrentGameState || Augment->HasPendingOffer())
	{
		return;
	}

	Augment->ServerRollAugmentChoices(AugmentChoiceCount);
	if (!Augment->HasPendingOffer())
	{
		return;
	}
	Augment->ServerShowPendingOffer(CurrentGameState->GetServerWorldTimeSeconds() + AugmentSelectSeconds);

	TWeakObjectPtr<UWHAugmentComponent> WeakAugment = Augment;
	FTimerHandle TimeoutHandle;
	GetWorldTimerManager().SetTimer(TimeoutHandle, FTimerDelegate::CreateWeakLambda(this, [WeakAugment]()
	{
		if (UWHAugmentComponent* PendingAugment = WeakAugment.Get())
		{
			PendingAugment->ForceSelectRandomPendingOffer();
		}
	}), AugmentSelectSeconds, false);
}

void AWHTutorialGameMode::FinishTutorialAndTravelToHub()
{
	if (!IsFinalStep())
	{
		UE_LOG(LogGameMode, Warning, TEXT("[WHTutorialGameMode] FinishTutorialAndTravelToHub ignored: step %d is not the final step"), CurrentIndex);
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

FWHTutorialProgressStruct AWHTutorialGameMode::MakeProgress() const
{
	FWHTutorialProgressStruct Progress;
	if (Steps.IsValidIndex(CurrentIndex))
	{
		const FWHTutorialStepStruct& Step = Steps[CurrentIndex];
		Progress.StepIndex = CurrentIndex;
		Progress.Objective = Step.Objective;
		Progress.StageText = Step.StageText;
		Progress.Description = Step.Description;
		Progress.Count = Count;
		Progress.RequiredCount = Step.RequiredCount;
		Progress.bShowCount = Step.bShowCount && Step.Objective != EWHTutorialObjectiveType::None;
		Progress.bCompleted = bCompleted;
	}
	return Progress;
}

void AWHTutorialGameMode::SendProgress(APlayerController* OnlyTo) const
{
	const FWHTutorialProgressStruct Progress = MakeProgress();
	if (!Progress.IsValid())
	{
		return;
	}

	if (AWHPlayerController* Target = Cast<AWHPlayerController>(OnlyTo))
	{
		Target->Client_UpdateTutorialProgress(Progress);
		return;
	}
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AWHPlayerController* PC = Cast<AWHPlayerController>(It->Get()))
		{
			PC->Client_UpdateTutorialProgress(Progress);
		}
	}
}

void AWHTutorialGameMode::HandleHitDealt(FGameplayTag Channel, const FWHHitDealtMessageStruct& Message)
{
	static const FGameplayTag Skill1Tag = FGameplayTag::RequestGameplayTag(TEXT("Ability.Skill1"));
	static const FGameplayTag Skill2Tag = FGameplayTag::RequestGameplayTag(TEXT("Ability.Skill2"));
	static const FGameplayTag BasicAttackTag = FGameplayTag::RequestGameplayTag(TEXT("Ability.Attack.Basic"));

	if (Message.SourceTags.HasTagExact(Skill1Tag))
	{
		ReportObjective(EWHTutorialObjectiveType::Skill1Hit);
	}
	else if (Message.SourceTags.HasTagExact(Skill2Tag))
	{
		ReportObjective(EWHTutorialObjectiveType::Skill2Hit);
	}
	else if (Message.SourceTags.HasTagExact(BasicAttackTag))
	{
		ReportObjective(Message.bDirect ? EWHTutorialObjectiveType::MeleeBasicAttackHit : EWHTutorialObjectiveType::RangedBasicAttackHit);
	}
}

void AWHTutorialGameMode::HandleLockOnChanged(FGameplayTag Channel, const FWHLockOnChangedMessageStruct& Message)
{
	if (Message.Target)
	{
		ReportObjective(EWHTutorialObjectiveType::LockOn);
		if (Message.SwitchDirection > 0)
		{
			ReportObjective(EWHTutorialObjectiveType::LockOnSwitchRight);
		}
		else if (Message.SwitchDirection < 0)
		{
			ReportObjective(EWHTutorialObjectiveType::LockOnSwitchLeft);
		}
	}
}

void AWHTutorialGameMode::HandleCollapsed(FGameplayTag Channel, const FWHCollapsedMessageStruct& Message)
{
	ReportObjective(EWHTutorialObjectiveType::Collapse);
}

void AWHTutorialGameMode::HandleDashed(FGameplayTag Channel, const FWHDashedMessageStruct& Message)
{
	ReportObjective(EWHTutorialObjectiveType::Dash);
}

void AWHTutorialGameMode::HandlePerfectDodged(FGameplayTag Channel, const FWHPerfectDodgedMessageStruct& Message)
{
	ReportObjective(EWHTutorialObjectiveType::PerfectDodge);
}
