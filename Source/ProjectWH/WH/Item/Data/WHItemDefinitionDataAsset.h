// WHItemDefinitionDataAsset.h

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WH/Item/Fragments/WHItemFragment.h"
#include "WHItemDefinitionDataAsset.generated.h"

	// 여러 아이템이 공유할 수 있는 기능 조합.
	// 개별 아이템의 ID, 외형, 수치는 아이템 DataTable에서 관리.
UCLASS(BlueprintType)
class PROJECTWH_API UWHItemDefinitionDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Instanced, BlueprintReadOnly,
		Category = "WH|Fragments")
	TArray<TObjectPtr<UWHItemFragment>> Fragments;
};