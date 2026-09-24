#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "WHGameplayAbility.generated.h"

class AWHCharacter;
class AWHPlayerController;
class UWHAbilitySystemComponent;

UCLASS()
class PROJECTWH_API UWHGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UWHGameplayAbility();

	UFUNCTION(BlueprintPure, Category = "WH|Ability")
	AWHCharacter* GetWHCharacterFromActorInfo() const;

	UFUNCTION(BlueprintPure, Category = "WH|Ability")
	AWHPlayerController* GetWHPlayerControllerFromActorInfo() const;

	UFUNCTION(BlueprintPure, Category = "WH|Ability")
	UWHAbilitySystemComponent* GetWHAbilitySystemComponentFromActorInfo() const;
};
