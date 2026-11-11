#include "WHHealingWellInteractableComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Characters/WHCharacter.h"
#include "WHHealingWellEffect.h"

UWHHealingWellInteractableComponent::UWHHealingWellInteractableComponent()
{
	SetIsReplicatedByDefault(true);
	InteractionText = NSLOCTEXT("WHHealingWell", "Use", "우물에서 회복");
}

void UWHHealingWellInteractableComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UWHHealingWellInteractableComponent, UsedPlayers);
}

bool UWHHealingWellInteractableComponent::CanInteract(const APawn* Instigator) const
{
	const AWHCharacter* Character = Cast<AWHCharacter>(Instigator);
	const APlayerState* PlayerState = Character ? Character->GetPlayerState() : nullptr;
	const UAbilitySystemComponent* ASC = Character
		? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Character) : nullptr;
	if (!PlayerState || !ASC || UsedPlayers.Contains(PlayerState))
	{
		return false;
	}

	const float Health = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute());
	const float MaxHealth = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute());
	return Health > 0.f && MaxHealth > 0.f && HealRatio > 0.f;
}

void UWHHealingWellInteractableComponent::Interact(APawn* Instigator)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !CanInteract(Instigator))
	{
		return;
	}

	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Instigator);
	const float Health = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute());
	const float MaxHealth = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute());
	const float Amount = FMath::Min(FMath::Max(0.f, MaxHealth - Health),
		MaxHealth * FMath::Clamp(HealRatio, 0.f, 1.f));
	if (Amount > 0.f)
	{
		const FGameplayTag HealTag = FGameplayTag::RequestGameplayTag(TEXT("Data.HealingWell.Amount"), false);
		if (!HealTag.IsValid())
		{
			return;
		}

		const FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(
			UWHHealingWellEffect::StaticClass(), 1.f, ASC->MakeEffectContext());
		if (!Spec.IsValid())
		{
			return;
		}
		Spec.Data->SetSetByCallerMagnitude(HealTag, Amount);
		ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
		if (ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute()) <= Health)
		{
			return;
		}
	}

	// Full health still counts as using the well once.
	UsedPlayers.AddUnique(Instigator->GetPlayerState());
}
