#include "WHAbility_Skill1.h"

UWHAbility_Skill1::UWHAbility_Skill1()
{
	AbilityTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Skill1"), false));
	AugmentTreeTag = FGameplayTag::RequestGameplayTag(TEXT("Skill1.Tree.Amplify"), false);
}
