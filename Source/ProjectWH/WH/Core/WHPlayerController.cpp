#include "WHPlayerController.h"
#include "WHGameMode.h"
#include "Loading/WHLoadingSubsystem.h"
#include "DefaultLevelSequenceInstanceData.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "WH/UI/WHInGameHUDWidget.h"
#include "UObject/ConstructorHelpers.h"

AWHPlayerController::AWHPlayerController()
{
	bShowMouseCursor = false;

	static ConstructorHelpers::FClassFinder<UWHInGameHUDWidget> HUDClass(
		TEXT("/Game/WH/UI/InGameUI/WBP_WHInGameHUDWidget"));
	if (HUDClass.Succeeded())
	{
		InGameHUDWidgetClass = HUDClass.Class;
	}
}

void AWHPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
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

	ULevelSequence* Sequence = Bonfire ? Bonfire->GetCutsceneSequence(Type) : nullptr;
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

	// 시퀀스는 화톳불 기준으로 만든다 — 방마다 같은 시퀀스를 재사용
	if (CutsceneActor)
	{
		CutsceneActor->bOverrideInstanceData = true;
		if (UDefaultLevelSequenceInstanceData* InstanceData = Cast<UDefaultLevelSequenceInstanceData>(CutsceneActor->DefaultInstanceData))
		{
			InstanceData->TransformOriginActor = Bonfire;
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
	if (UWHLoadingSubsystem* LoadingSubsystem = GetGameInstance()->GetSubsystem<UWHLoadingSubsystem>())
	{
		LoadingSubsystem->ClientTravel(URL, true);
	}
}
