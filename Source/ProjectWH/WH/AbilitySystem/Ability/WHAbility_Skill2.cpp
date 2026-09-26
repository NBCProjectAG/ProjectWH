#include "WHAbility_Skill2.h"

UWHAbility_Skill2::UWHAbility_Skill2()
{
	AbilityTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Skill2"), false));
	AugmentTreeTag = FGameplayTag::RequestGameplayTag(TEXT("Skill2.Tree.Persistent"), false);
}
