//WHOrbInteractableComponent.cpp

#include "WHOrbInteractableComponent.h"

#include "WH/PCG/Orb/WHRoomLightOrb.h"
#include "Net/UnrealNetwork.h"

UWHOrbInteractableComponent::UWHOrbInteractableComponent()
{
	SetIsReplicatedByDefault(true);

	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickInterval = 0.1f;

	InteractionText = NSLOCTEXT(
		"WHOrbInteraction",
		"ActivateSwitch",
		"스위치 작동");
}

void UWHOrbInteractableComponent::TickComponent(
	float DeltaTime,
	ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	AWHRoomLightOrb* Orb = Cast<AWHRoomLightOrb>(GetOwner());

	if (!IsValid(Orb) || !Orb->HasAuthority())
	{
		return;
	}

	const bool bNewAvailable = Orb->CanBreakByInteraction();

	if (bAvailable != bNewAvailable)
	{
		bAvailable = bNewAvailable;
		Orb->ForceNetUpdate();
	}
}

void UWHOrbInteractableComponent::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UWHOrbInteractableComponent, bAvailable);
}

bool UWHOrbInteractableComponent::CanInteract(
	const APawn* Instigator) const
{
	const AWHRoomLightOrb* Orb =
		Cast<AWHRoomLightOrb>(GetOwner());

	if (!IsValid(Instigator) || !IsValid(Orb))
	{
		return false;
	}

	return Orb->HasAuthority()
		? Orb->CanBreakByInteraction()
		: bAvailable;
}

void UWHOrbInteractableComponent::Interact(APawn* Instigator)
{
	AWHRoomLightOrb* Orb = Cast<AWHRoomLightOrb>(GetOwner());

	if (!IsValid(Instigator)
		|| !IsValid(Orb)
		|| !Orb->HasAuthority())
	{
		return;
	}

	// 입력된 순간의 조건을 서버에서 다시 확인한다.
	Orb->BreakByInteraction();
}