// WHItemDefinitionRowStruct.h

#pragma once

#include "CoreMinimal.h"
#include "GridInventoryTypes.h"
#include "GameplayTagContainer.h"
#include "WH/Item/Data/WHItemDefinitionDataAsset.h"
#include "WHItemDefinitionRowStruct.generated.h"

class UStaticMesh;

	// Row Name이 아이템 ID.
	// 이름, 아이콘, 크기, 스택, 회전, 장비 슬롯은 부모 구조체에.
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHItemDefinitionRowStruct : public FGridItemDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Item", meta = (MultiLine = "true"))
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Appearance")
	TSoftObjectPtr<UStaticMesh> WorldDropMesh;

		// 이 아이템이 사용할 공통 Fragment 조합.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Definition")
	TSoftObjectPtr<UWHItemDefinitionDataAsset> ItemDefinition;

		// 사용 효과에 전달할 아이템별 수치.
		// 같은 태그가 Fragment에도 있으면 이 값을 우선.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Use")
	TMap<FGameplayTag, float> UseEffectMagnitudeOverrides;
};