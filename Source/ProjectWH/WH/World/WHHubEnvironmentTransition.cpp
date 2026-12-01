#include "WH/World/WHHubEnvironmentTransition.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "WH/Core/WHPlayerController.h"
#include "WorldPartition/DataLayer/DataLayerAsset.h"
#include "WorldPartition/DataLayer/DataLayerManager.h"
#include "WorldPartition/WorldPartitionSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogWHHubTransition, Log, All);

namespace
{
	// Original BP_Hub_EnvironmentTransition camera fades and minimum holds.
	constexpr float FadeOutSeconds = 0.4f;
	constexpr float SwitchDelaySeconds = 0.6f;
	constexpr float RevealDelaySeconds = 1.0f;
	constexpr float RuinedFadeInSeconds = 0.6f;
	constexpr float NormalFadeInSeconds = 0.4f;
	constexpr float StreamingTimeoutSeconds = 12.f;
	const FLinearColor RuinedFadeColor(0.03f, 0.015f, 0.01f);
	const FLinearColor NormalFadeColor(1.f, 0.92f, 0.78f);

	void StartCoveredFade(APlayerController& Controller, bool bRuined)
	{
		Controller.SetIgnoreMoveInput(true);
		APlayerCameraManager* Camera = Controller.PlayerCameraManager;
		Camera->StartCameraFade(Camera->bEnableFading ? Camera->FadeAmount : 0.f, 1.f, FadeOutSeconds,
			bRuined ? RuinedFadeColor : NormalFadeColor, false, true);
	}

	bool IsCameraCovered(const APlayerController& Controller)
	{
		const APlayerCameraManager* Camera = Controller.PlayerCameraManager;
		return Camera && Camera->bEnableFading && Camera->FadeAmount >= 1.f - KINDA_SMALL_NUMBER;
	}

	void ReleaseCoveredFade(APlayerController& Controller, bool bFadeIn, bool bRuined)
	{
		Controller.SetIgnoreMoveInput(false);
		if (APlayerCameraManager* Camera = Controller.PlayerCameraManager)
		{
			if (bFadeIn)
			{
				Camera->StartCameraFade(Camera->bEnableFading ? Camera->FadeAmount : 1.f, 0.f,
					bRuined ? RuinedFadeInSeconds : NormalFadeInSeconds,
					bRuined ? RuinedFadeColor : NormalFadeColor, false, false);
			}
			else
			{
				Camera->StopCameraFade();
			}
		}
	}
}

AWHHubEnvironmentTransition::AWHHubEnvironmentTransition()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

void AWHHubEnvironmentTransition::FPlayerHold::FreezeMovement()
{
	UCharacterMovementComponent* Movement = Pawn->GetCharacterMovement();
	SavedMode = Movement->MovementMode;
	SavedCustomMode = Movement->CustomMovementMode;
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	bFrozen = true;
}

void AWHHubEnvironmentTransition::FPlayerHold::Release(APlayerController* PlayerController)
{
	if (ACharacter* Player = Pawn.Get())
	{
		UCharacterMovementComponent* Movement = Player->GetCharacterMovement();
		if (bFrozen && Movement->MovementMode == MOVE_None)
		{
			Movement->SetMovementMode(SavedMode, SavedCustomMode);
		}
		if (bHadPawnView && PlayerController && PlayerController->GetPawn() == Player
			&& PlayerController->GetViewTarget() != Player)
		{
			PlayerController->SetViewTarget(Player);
		}
	}
	*this = {};
}

void AWHHubEnvironmentTransition::BeginPlay()
{
	Super::BeginPlay();

	USphereComponent* Sphere = FindComponentByClass<USphereComponent>();
	if (GetNetMode() == NM_Client || !Sphere || !NormalLayer || !RuinedLayer || !UDataLayerManager::GetDataLayerManager(this))
	{
		return;
	}

	Trigger = Sphere;
	Sphere->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::OnTriggerEntered);
	Sphere->OnComponentEndOverlap.AddDynamic(this, &ThisClass::OnTriggerExited);

	TArray<AActor*> Overlaps;
	Sphere->GetOverlappingActors(Overlaps, ACharacter::StaticClass());
	for (AActor* Actor : Overlaps)
	{
		ACharacter* Player = CastChecked<ACharacter>(Actor);
		RequestTransition(Player, Player->GetCapsuleComponent());
	}
}

void AWHHubEnvironmentTransition::OnTriggerEntered(UPrimitiveComponent* Component, AActor* OtherActor,
	UPrimitiveComponent* OtherComponent, int32 BodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	RequestTransition(OtherActor, OtherComponent);
}

void AWHHubEnvironmentTransition::OnTriggerExited(UPrimitiveComponent* Component, AActor* OtherActor,
	UPrimitiveComponent* OtherComponent, int32 BodyIndex)
{
	RequestTransition(OtherActor, OtherComponent);
}

void AWHHubEnvironmentTransition::RequestTransition(AActor* OtherActor, UPrimitiveComponent* OtherComponent)
{
	if (Phase != EPhase::Idle || !Trigger.IsValid())
	{
		return;
	}

	ACharacter* Player = Cast<ACharacter>(OtherActor);
	APlayerController* PlayerController = Player ? Cast<APlayerController>(Player->GetController()) : nullptr;
	if (!PlayerController || OtherComponent != Player->GetCapsuleComponent())
	{
		return;
	}

	const bool bLocalPlayer = PlayerController->IsLocalController();
	AWHPlayerController* RemoteController = Cast<AWHPlayerController>(PlayerController);
	if (bLocalPlayer ? !PlayerController->PlayerCameraManager : !RemoteController)
	{
		return;
	}

	const bool bInside = Trigger->IsOverlappingComponent(OtherComponent);
	if (bInside == bShowingRuined)
	{
		return;
	}

	AuthorityHold.Pawn = Player;
	AuthorityHold.bHadPawnView = bLocalPlayer && PlayerController->GetViewTarget() == Player;
	Controller = PlayerController;
	bDestinationRuined = bInside;
	bFadeToRuined = bInside;
	bRollingBack = false;
	Phase = EPhase::FadingOut;
	PhaseStartTime = GetWorld()->GetTimeSeconds();
	Deadline = PhaseStartTime + StreamingTimeoutSeconds;
	bCameraCovered = bLocalPlayer;
	if (bLocalPlayer)
	{
		StartCoveredFade(*PlayerController, bFadeToRuined);
	}
	else
	{
		RemoteController->Client_BeginHubEnvironmentFade(this, ++TransitionSequence, bFadeToRuined);
	}
	SetActorTickEnabled(true);
}

void AWHHubEnvironmentTransition::BeginRemotePlayerFade(AWHPlayerController& PlayerController, uint32 Sequence, bool bRuined)
{
	ACharacter* Player = Cast<ACharacter>(PlayerController.GetPawn());
	if (GetNetMode() != NM_Client || !PlayerController.IsLocalController()
		|| !PlayerController.PlayerCameraManager || !Player)
	{
		return;
	}

	if (RemoteSequence != 0)
	{
		FinishRemotePlayerFade(false);
	}
	RemoteLocalController = &PlayerController;
	ClientHold.Pawn = Player;
	ClientHold.bHadPawnView = PlayerController.GetViewTarget() == Player;
	RemoteSequence = Sequence;
	bRemoteFadeToRuined = bRuined;
	const float Now = GetWorld()->GetTimeSeconds();
	RemoteFadeOutEnd = Now + SwitchDelaySeconds;
	RemoteDeadline = Now + 2.f * StreamingTimeoutSeconds + SwitchDelaySeconds;
	StartCoveredFade(PlayerController, bRemoteFadeToRuined);
	SetActorTickEnabled(true);
	UE_LOG(LogWHHubTransition, Log, TEXT("Hub client camera fade started"));
}

void AWHHubEnvironmentTransition::ConfirmRemotePlayerFade(AWHPlayerController& PlayerController, uint32 Sequence)
{
	if (GetNetMode() != NM_Client && Phase == EPhase::FadingOut
		&& Controller.Get() == &PlayerController && TransitionSequence == Sequence)
	{
		bCameraCovered = true;
	}
}

void AWHHubEnvironmentTransition::WaitForRemotePlayerReveal(AWHPlayerController& PlayerController, uint32 Sequence, bool bRuined)
{
	if (RemoteLocalController.Get() != &PlayerController || RemoteSequence != Sequence)
	{
		return;
	}

	bRemoteRevealRequested = true;
	bRemoteDestinationRuined = bRuined;
	RemoteDeadline = GetWorld()->GetTimeSeconds() + StreamingTimeoutSeconds;
}

void AWHHubEnvironmentTransition::ConfirmRemotePlayerReady(AWHPlayerController& PlayerController, uint32 Sequence)
{
	if (GetNetMode() != NM_Client && Phase == EPhase::WaitingForClient
		&& Controller.Get() == &PlayerController && TransitionSequence == Sequence)
	{
		FinishTransition(false);
	}
}

void AWHHubEnvironmentTransition::TickRemotePlayerFade(float Now)
{
	AWHPlayerController* PlayerController = RemoteLocalController.Get();
	ACharacter* Player = ClientHold.Pawn.Get();
	if (!PlayerController || Now >= RemoteDeadline)
	{
		UE_LOG(LogWHHubTransition, Warning, TEXT("Hub client fade timed out before local readiness"));
		FinishRemotePlayerFade(true);
		return;
	}

	if (!Player || PlayerController->GetPawn() != Player)
	{
		FinishRemotePlayerFade(true);
		return;
	}

	if (!bRemoteFadeAcknowledged && !bRemoteRevealRequested && Now >= RemoteFadeOutEnd
		&& IsCameraCovered(*PlayerController) && CanFreeze(Player))
	{
		ClientHold.FreezeMovement();
		bRemoteFadeAcknowledged = true;
		PlayerController->Server_ConfirmHubEnvironmentFade(this, RemoteSequence);
	}
	if (!bRemoteRevealRequested)
	{
		return;
	}

	if (!AreDestinationLayersActive(bRemoteDestinationRuined))
	{
		RemoteLayerChangeFrame = 0;
		return;
	}
	if (RemoteLayerChangeFrame == 0)
	{
		RemoteLayerChangeFrame = GFrameCounter;
	}
	if (IsStreamingComplete(RemoteLayerChangeFrame) && HasWalkableFloor(Player))
	{
		PlayerController->Server_ConfirmHubEnvironmentReady(this, RemoteSequence);
		UE_LOG(LogWHHubTransition, Log, TEXT("Hub client %s ready; revealing"),
			bRemoteDestinationRuined ? TEXT("ruined") : TEXT("normal"));
		FinishRemotePlayerFade(true);
	}
}

void AWHHubEnvironmentTransition::FinishRemotePlayerFade(bool bFadeIn)
{
	AWHPlayerController* PlayerController = RemoteLocalController.Get();
	ClientHold.Release(bFadeIn ? PlayerController : nullptr);
	if (PlayerController)
	{
		ReleaseCoveredFade(*PlayerController, bFadeIn, bRemoteFadeToRuined);
	}
	RemoteLocalController.Reset();
	RemoteSequence = 0;
	RemoteLayerChangeFrame = 0;
	bRemoteFadeAcknowledged = false;
	bRemoteRevealRequested = false;
	SetActorTickEnabled(false);
}

void AWHHubEnvironmentTransition::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const float Now = GetWorld()->GetTimeSeconds();
	if (GetNetMode() == NM_Client)
	{
		TickRemotePlayerFade(Now);
		return;
	}
	ACharacter* Player = AuthorityHold.Pawn.Get();
	if (!Player || !Controller.IsValid() || Controller->GetPawn() != Player)
	{
		SetLayerState(bShowingRuined, true);
		SetLayerState(!bShowingRuined, false);
		FinishTransition(true);
		return;
	}

	if (Now >= Deadline)
	{
		if (Phase == EPhase::WaitingForClient)
		{
			UE_LOG(LogWHHubTransition, Warning, TEXT("Hub released server movement after waiting for the client"));
			FinishTransition(false);
		}
		else if (Phase == EPhase::FadingOut || bRollingBack)
		{
			SetLayerState(bShowingRuined, true);
			SetLayerState(!bShowingRuined, false);
			FinishTransition(true);
		}
		else
		{
			RollBack();
		}
		return;
	}

	switch (Phase)
	{
	case EPhase::FadingOut:
		if (bCameraCovered && Now >= PhaseStartTime + SwitchDelaySeconds
			&& (!Controller->IsLocalController() || IsCameraCovered(*Controller.Get())))
		{
			if (!Trigger.IsValid() ||
				Trigger->IsOverlappingComponent(Player->GetCapsuleComponent()) != bDestinationRuined)
			{
				FinishTransition(true);
			}
			else if (CanFreeze(Player))
			{
				BeginLayerSwitch();
			}
		}
		break;

	case EPhase::ShowingDestination:
		if (IsStreamingComplete(LayerChangeFrame))
		{
			if (!SetLayerState(!bDestinationRuined, false))
			{
				RollBack();
				break;
			}
			Phase = EPhase::HidingSource;
			LayerChangeFrame = GFrameCounter;
		}
		break;

	case EPhase::HidingSource:
		if (Now >= LayerSwitchTime + RevealDelaySeconds
			&& IsStreamingComplete(LayerChangeFrame) && HasWalkableFloor(Player))
		{
			bShowingRuined = bDestinationRuined;
			UE_LOG(LogWHHubTransition, Log, TEXT("Hub %s ready in %.2f seconds; revealing"),
				bShowingRuined ? TEXT("ruined") : TEXT("normal"), Now - PhaseStartTime);
			if (Controller->IsLocalController())
			{
				FinishTransition(true);
			}
			else
			{
				Phase = EPhase::WaitingForClient;
				Deadline = Now + StreamingTimeoutSeconds;
				CastChecked<AWHPlayerController>(Controller.Get())->Client_RevealHubEnvironment(
					this, TransitionSequence, bShowingRuined);
			}
		}
		break;

	case EPhase::WaitingForClient:
	case EPhase::Idle:
		break;
	}
}

void AWHHubEnvironmentTransition::BeginLayerSwitch()
{
	AuthorityHold.FreezeMovement();

	if (!SetLayerState(bDestinationRuined, true))
	{
		RollBack();
		return;
	}

	Phase = EPhase::ShowingDestination;
	LayerSwitchTime = GetWorld()->GetTimeSeconds();
	LayerChangeFrame = GFrameCounter;
}

void AWHHubEnvironmentTransition::RollBack()
{
	if (bRollingBack || !SetLayerState(bShowingRuined, true))
	{
		FinishTransition(true);
		return;
	}

	UE_LOG(LogWHHubTransition, Warning, TEXT("Hub destination was not ready; restoring the previous environment"));
	bRollingBack = true;
	bDestinationRuined = bShowingRuined;
	Phase = EPhase::ShowingDestination;
	LayerSwitchTime = GetWorld()->GetTimeSeconds();
	LayerChangeFrame = GFrameCounter;
	Deadline = LayerSwitchTime + StreamingTimeoutSeconds;
}

bool AWHHubEnvironmentTransition::SetLayerState(bool bRuined, bool bVisible) const
{
	UDataLayerManager* Manager = UDataLayerManager::GetDataLayerManager(this);
	const UDataLayerInstance* Layer = Manager
		? Manager->GetDataLayerInstanceFromAsset(bRuined ? RuinedLayer : NormalLayer)
		: nullptr;
	if (!Layer)
	{
		return false;
	}

	const EDataLayerRuntimeState State = bVisible ? EDataLayerRuntimeState::Activated : EDataLayerRuntimeState::Loaded;
	return Manager->GetDataLayerInstanceRuntimeState(Layer) == State
		|| Manager->SetDataLayerInstanceRuntimeState(Layer, State);
}

bool AWHHubEnvironmentTransition::AreDestinationLayersActive(bool bRuined) const
{
	const UDataLayerManager* Manager = UDataLayerManager::GetDataLayerManager(this);
	if (!Manager)
	{
		return false;
	}
	const UDataLayerInstance* Destination = Manager->GetDataLayerInstanceFromAsset(bRuined ? RuinedLayer : NormalLayer);
	const UDataLayerInstance* Source = Manager->GetDataLayerInstanceFromAsset(bRuined ? NormalLayer : RuinedLayer);
	return Destination && Source
		&& Manager->GetDataLayerInstanceEffectiveRuntimeState(Destination) == EDataLayerRuntimeState::Activated
		&& Manager->GetDataLayerInstanceEffectiveRuntimeState(Source) == EDataLayerRuntimeState::Loaded;
}

bool AWHHubEnvironmentTransition::IsStreamingComplete(uint64 ChangeFrame) const
{
	// Give World Partition a full frame to consume the new layer state before polling.
	UWorldPartitionSubsystem* Partition = GetWorld()->GetSubsystem<UWorldPartitionSubsystem>();
	return GFrameCounter > ChangeFrame + 1 && Partition && Partition->IsAllStreamingCompleted();
}

bool AWHHubEnvironmentTransition::HasWalkableFloor(ACharacter* Player) const
{
	if (!Player)
	{
		return false;
	}
	UCharacterMovementComponent* Movement = Player->GetCharacterMovement();
	FFindFloorResult Floor;
	Movement->FindFloor(Player->GetCapsuleComponent()->GetComponentLocation(), Floor, false);
	return Floor.IsWalkableFloor();
}

bool AWHHubEnvironmentTransition::CanFreeze(ACharacter* Player) const
{
	return Player->GetCharacterMovement()->IsMovingOnGround() && HasWalkableFloor(Player);
}

void AWHHubEnvironmentTransition::FinishTransition(bool bFadeIn)
{
	APlayerController* PlayerController = Controller.Get();
	AuthorityHold.Release(bFadeIn ? PlayerController : nullptr);
	if (PlayerController)
	{
		if (PlayerController->IsLocalController())
		{
			ReleaseCoveredFade(*PlayerController, bFadeIn, bFadeToRuined);
		}
		else if (bFadeIn)
		{
			CastChecked<AWHPlayerController>(PlayerController)->Client_RevealHubEnvironment(this, TransitionSequence, bShowingRuined);
		}
	}

	Controller.Reset();
	Phase = EPhase::Idle;
	SetActorTickEnabled(false);
}

void AWHHubEnvironmentTransition::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (RemoteSequence != 0)
	{
		FinishRemotePlayerFade(false);
	}
	if (Phase != EPhase::Idle)
	{
		FinishTransition(false);
	}
	Super::EndPlay(EndPlayReason);
}
