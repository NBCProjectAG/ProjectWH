#include "WHSacrificeChestInteractionComponent.h"
#include "WHSacrificeChest.h"
#include "WHRoomSacrificeComponent.h"
#include "GameFramework/Pawn.h"

UWHSacrificeChestInteractionComponent::UWHSacrificeChestInteractionComponent()
{
	bLootableFromStart = false;
	AutoLootRadius = 0.f;
	bUseRunSeed = true;
	InteractionText = NSLOCTEXT("WHRitual","Start","의식 시작");
}

bool UWHSacrificeChestInteractionComponent::CanInteract(const APawn* Instigator) const
{
	const AWHSacrificeChest* Chest = Cast<AWHSacrificeChest>(GetOwner());
	if (!Chest || !Chest->Ritual || IsLootSuppressed()) return false;
	if (Chest->Ritual->State == EWHSacrificeState::Waiting) return Chest->Ritual->CanStart(Instigator);
	return Chest->Ritual->State == EWHSacrificeState::RewardReady && Super::CanInteract(Instigator);
}

void UWHSacrificeChestInteractionComponent::Interact(APawn* Instigator)
{
	AWHSacrificeChest* Chest = Cast<AWHSacrificeChest>(GetOwner());
	if (!Chest || !Chest->HasAuthority() || !CanInteract(Instigator)) return;
	if (Chest->Ritual->State == EWHSacrificeState::Waiting) Chest->Ritual->TryStart(Instigator);
	else if (Chest->Ritual->State == EWHSacrificeState::RewardReady)
	{
		Super::Interact(Instigator);
		// An inventory that is full leaves the reward claimable; show the opened state only after completion.
		if (!Super::CanInteract(Instigator)) Chest->MarkOpened(Instigator->GetPlayerState());
	}
}

const FText& UWHSacrificeChestInteractionComponent::GetInteractionText() const
{
	static const FText StartText = NSLOCTEXT("WHRitual","Start","의식 시작");
	static const FText ClaimText = NSLOCTEXT("WHRitual","Claim","보상 획득");
	const AWHSacrificeChest* Chest = Cast<AWHSacrificeChest>(GetOwner());
	return Chest && Chest->Ritual && Chest->Ritual->State == EWHSacrificeState::RewardReady
		? ClaimText : StartText;
}
