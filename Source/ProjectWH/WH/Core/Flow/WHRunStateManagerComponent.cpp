#include "WHRunStateManagerComponent.h"
#include "WHRunStateBase.h"
#include "../WHGameState.h"
#include "Net/UnrealNetwork.h"
#include "WH/Core/Message/WHMessageTags.h"

UWHRunStateManagerComponent::UWHRunStateManagerComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	SetIsReplicatedByDefault(true);
}

void UWHRunStateManagerComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UWHRunStateManagerComponent, CurrentPhaseStateData);
}

void UWHRunStateManagerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		if (CurrentStateInstance)
		{
			CurrentStateInstance->OnUpdateState(DeltaTime);
		}
	}
}

void UWHRunStateManagerComponent::ChangeState(TSubclassOf<UWHRunStateBase> NewStateClass)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	EWHRunPhaseType PreviousPhase = CurrentPhaseStateData.PhaseType;

	if (CurrentStateInstance)
	{
		CurrentStateInstance->OnExitState();
		CurrentStateInstance = nullptr;
	}

	if (NewStateClass)
	{
		CurrentStateInstance = NewObject<UWHRunStateBase>(this, NewStateClass);
		AWHGameState* GS = GetOwningGameState();
		CurrentStateInstance->OnEnterState(GS);

		CurrentPhaseStateData.PhaseType = CurrentStateInstance->GetPhaseType();
		CurrentPhaseStateData.Payload = FWHRunPhasePayloadStruct();
		CurrentStateInstance->GetReplicatedPayload(CurrentPhaseStateData.Payload);
	}
	else
	{
		CurrentPhaseStateData.PhaseType = EWHRunPhaseType::None;
		CurrentPhaseStateData.Payload = FWHRunPhasePayloadStruct();
	}

	UE_LOG(LogTemp, Log, TEXT("[WHRunState] Phase %s -> %s"),
		*UEnum::GetValueAsString(PreviousPhase), *UEnum::GetValueAsString(CurrentPhaseStateData.PhaseType));
	BroadcastStateChangeEvents(PreviousPhase, true, true);
}

void UWHRunStateManagerComponent::RefreshCurrentPhasePayload()
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !CurrentStateInstance)
	{
		return;
	}

	CurrentStateInstance->GetReplicatedPayload(CurrentPhaseStateData.Payload);
	BroadcastStateChangeEvents(CurrentPhaseStateData.PhaseType, false, true);
}

void UWHRunStateManagerComponent::OnRep_PhaseStateData(const FWHRunPhaseStateDataStruct& PreviousStateData)
{
	const bool bPhaseChanged = (CurrentPhaseStateData.PhaseType != PreviousStateData.PhaseType);
	const bool bPayloadChanged = true;

	BroadcastStateChangeEvents(PreviousStateData.PhaseType, bPhaseChanged, bPayloadChanged);
}

AWHGameState* UWHRunStateManagerComponent::GetOwningGameState() const
{
	return Cast<AWHGameState>(GetOwner());
}

void UWHRunStateManagerComponent::BroadcastStateChangeEvents(EWHRunPhaseType PreviousPhase, bool bPhaseChanged, bool bPayloadChanged)
{
	if (bPhaseChanged)
	{
		OnPhaseChanged.Broadcast(CurrentPhaseStateData.PhaseType, PreviousPhase);
	}

	if (bPayloadChanged)
	{
		OnPhasePayloadUpdated.Broadcast(CurrentPhaseStateData.Payload);
	}

	if (bPhaseChanged)
	{
		FWHRunPhaseChangedMessageStruct Message;
		Message.NewPhase = CurrentPhaseStateData.PhaseType;
		Message.PreviousPhase = PreviousPhase;
		Message.Payload = CurrentPhaseStateData.Payload;
		WHMessageTags::Broadcast(this, WHMessageTags::GetRunPhaseChangedTag(Message.NewPhase), Message);
	}

	if (bPayloadChanged)
	{
		WHMessageTags::Broadcast(this, WHMessageTags::Run_PayloadUpdated, CurrentPhaseStateData.Payload);
	}
}
