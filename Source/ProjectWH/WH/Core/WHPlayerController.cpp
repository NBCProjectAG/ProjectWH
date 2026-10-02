#include "WHPlayerController.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WHGameMode.h"
#include "Loading/WHLoadingSubsystem.h"
#include "Session/WHSessionSubsystem.h"
#include "DefaultLevelSequenceInstanceData.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "WH/UI/InGame/WHInGameHUDWidget.h"
#include "WH/UI/InGame/WHRunResultWidget.h"
#include "WH/UI/Party/WHPartyBoardWidget.h"
#include "WH/Record/WHRecordSubsystem.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "UObject/ConstructorHelpers.h"
#include "Net/UnrealNetwork.h"

AWHPlayerController::AWHPlayerController()
{
	bShowMouseCursor = false;

	static ConstructorHelpers::FClassFinder<UWHInGameHUDWidget> HUDClass(
		TEXT("/Game/WH/UI/InGameUI/WBP_WHInGameHUDWidget"));
	if (HUDClass.Succeeded())
	{
		InGameHUDWidgetClass = HUDClass.Class;
	}

	static ConstructorHelpers::FClassFinder<UWHRunResultWidget> RunResultClass(
		TEXT("/Game/WH/UI/InGameUI/WBP_WHRunResult"));
	if (RunResultClass.Succeeded())
	{
		RunResultWidgetClass = RunResultClass.Class;
	}
}

void AWHPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		// Read actual GAS state, including expiration/removal and server correction.
        GetWorldTimerManager().SetTimer(HUDGameplayStateTimer, this,
            &ThisClass::RefreshHUDGameplayState, 0.05f, true);
        // Default to game-only input mode
		FInputModeGameOnly InputMode;
		SetInputMode(InputMode);

		if (!InGameHUDWidget && InGameHUDWidgetClass)
		{
			InGameHUDWidget = CreateWidget<UWHInGameHUDWidget>(this, InGameHUDWidgetClass);
			if (InGameHUDWidget)
			{
				InGameHUDWidget->AddToViewport();
			}
		}

		if (UWHLoadingSubsystem* LoadingSubsystem = GetGameInstance()->GetSubsystem<UWHLoadingSubsystem>())
		{
			LoadingSubsystem->NotifyLocalPlayerControllerReady(this);
		}
	}
}

void AWHPlayerController::RequestSetMapVisibility(bool bVisible)
{
	if (!IsLocalController())
	{
		return;
	}

	OnMapVisibilityChanged.Broadcast(bVisible);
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

void AWHPlayerController::Client_ReceiveRunResult_Implementation(const FWHRunResultStruct& Result)
{
	UE_LOG(LogTemp, Log, TEXT("[WHRecord] Result received (%d players)"), Result.Party.Num());
	if (UWHRecordSubsystem* Records = UWHRecordSubsystem::Get(this))
	{
		Records->HandleRunResult(Result);
	}

	if (RunResultWidgetClass && !RunResultWidget)
	{
		RunResultWidget = CreateWidget<UWHRunResultWidget>(this, RunResultWidgetClass);
		if (RunResultWidget)
		{
			RunResultWidget->AddToViewport(30);
			RunResultWidget->SetOutcome(Result.Outcome);
		}
	}
}

void AWHPlayerController::Client_OpenRecordArchive_Implementation(AActor* Keeper)
{
	FWHRecordArchiveOpenedMessageStruct Message;
	Message.Keeper = Keeper;
	WHMessageTags::Broadcast(this, WHMessageTags::Record_ArchiveOpened, Message);
}

void AWHPlayerController::Client_OpenPartyBoard_Implementation(TSubclassOf<UWHPartyBoardWidget> WidgetClass)
{
	if (!WidgetClass || (PartyBoardWidget.IsValid() && PartyBoardWidget->IsInViewport()))
	{
		return;
	}

	PartyBoardWidget = CreateWidget<UWHPartyBoardWidget>(this, WidgetClass);
	if (PartyBoardWidget.IsValid())
	{
		PartyBoardWidget->AddToViewport(10);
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

void AWHPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    GetWorldTimerManager().ClearTimer(HUDGameplayStateTimer);
    Super::EndPlay(EndPlayReason);
}

void AWHPlayerController::RefreshHUDGameplayState()
{
    if (!IsLocalController() || !IsValid(InGameHUDWidget.Get()) || !InGameHUDWidget->IsInViewport()) return;
    const AWHCharacter* HUDCharacter = Cast<AWHCharacter>(GetPawn());
    const UAbilitySystemComponent* ASC = HUDCharacter ? HUDCharacter->GetAbilitySystemComponent() : nullptr;

    // Re-querying also covers a late ASC/attribute initialization and possession changes.
    const float Health = ASC ? ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute()) : 0.f;
    const float MaxHealth = ASC ? ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute()) : 0.f;
    InGameHUDWidget->UpdateHealth(Health, MaxHealth);

    const FName TagNames[] = { FName(TEXT("Cooldown.Skill1")), FName(TEXT("Cooldown.Skill2")) };
    for (int32 Index = 0; Index < 2; ++Index)
    {
        float Remaining = 0.f;
        float Duration = 0.f;
        const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(TagNames[Index], false);
        if (ASC && Tag.IsValid())
        {
            FGameplayTagContainer CooldownQueryTags;
            CooldownQueryTags.AddTag(Tag);
            const auto Times = ASC->GetActiveEffectsTimeRemainingAndDuration(
                FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(CooldownQueryTags));
            // Prediction and server effects may overlap: keep the longest remaining lock.
            for (const TPair<float, float>& Time : Times)
            {
                if (FMath::IsFinite(Time.Key) && FMath::IsFinite(Time.Value) &&
                    Time.Key > Remaining && Time.Value > 0.f)
                {
                    Remaining = Time.Key;
                    Duration = Time.Value;
                }
            }
        }
        const float Percent = Duration > 0.f ? FMath::Clamp(Remaining / Duration, 0.f, 1.f) : 0.f;
        InGameHUDWidget->SetGameplayCooldownPercent(Index, Percent);
    }
}