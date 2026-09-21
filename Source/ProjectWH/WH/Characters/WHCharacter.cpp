#include "WHCharacter.h"
#include "../AbilitySystem/Component/WHAbilitySystemComponent.h"
#include "../AbilitySystem/Attribute/WHCharacterAttributeSet.h"

AWHCharacter::AWHCharacter()
{
	AbilitySystemComponent = CreateDefaultSubobject<UWHAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AttributeSet = CreateDefaultSubobject<UWHCharacterAttributeSet>(TEXT("AttributeSet"));
}

UAbilitySystemComponent* AWHCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void AWHCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	InitAbilityActorInfo();
}

void AWHCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	InitAbilityActorInfo();
}

void AWHCharacter::InitAbilityActorInfo()
{
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitAbilityActorInfo(this, this);
	}
}
