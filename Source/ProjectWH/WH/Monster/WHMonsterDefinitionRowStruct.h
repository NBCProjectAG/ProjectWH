#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "WHMonsterDefinitionRowStruct.generated.h"

class UTexture2D;

/**
 * 몬스터 도감 한 칸 (/Game/WH/Monster/Data/DT_WHMonsters). RowName = 종류 태그의 마지막 이름 (예: Goblin).
 * 몬스터 BP의 SpeciesTag와 같은 태그를 넣으면 처치 수, 도감 해금, 사망 원인에 자동으로 잡힌다 (RECORDS.md §6.2).
 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHMonsterDefinitionRowStruct : public FTableRowBase
{
	GENERATED_BODY()

	/** Monster.Species.<이름> (보스는 Monster.Species.Boss.<이름>) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Monster", meta = (Categories = "Monster.Species"))
	FGameplayTag SpeciesTag;

	/** 도감 / 사망 원인에 보일 이름 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Monster")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Monster")
	TSoftObjectPtr<UTexture2D> Icon;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Monster", meta = (MultiLine = "true"))
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Monster")
	bool bIsBoss = false;
};
