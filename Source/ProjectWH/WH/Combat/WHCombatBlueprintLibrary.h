#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "WHCombatBlueprintLibrary.generated.h"

class UGameplayEffect;

/** BP 액터(투사체 등)가 타격 표 줄로 피해를 줄 때 쓰는 함수 모음 */
UCLASS()
class PROJECTWH_API UWHCombatBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * 서버: TargetActor에 DamageEffectClass 피해를 준다. DamageId = 타격 표(DT_WHDamage) 줄.
	 * Instigator의 ASC로 스펙을 만든다. 대상이나 Instigator에 ASC가 없으면 false.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Combat")
	static bool ApplyDamageWithRow(
		AActor* Instigator,
		AActor* EffectCauser,
		AActor* TargetActor,
		TSubclassOf<UGameplayEffect> DamageEffectClass,
		FName DamageId);
};
