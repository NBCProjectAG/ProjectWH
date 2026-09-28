#include "WHAbility_Skill1.h"

UWHAbility_Skill1::UWHAbility_Skill1()
{
	FGameplayTagContainer Tags = GetAssetTags();
	Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Skill1"), false));
	SetAssetTags(Tags);
	AugmentTreeTag = FGameplayTag::RequestGameplayTag(TEXT("Skill1.Tree.Amplify"), false);
}
