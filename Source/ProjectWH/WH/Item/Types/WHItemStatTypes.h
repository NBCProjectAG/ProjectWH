// WHItemStatTypes.h

// WHItemStatTypes.h

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "WHItemStatTypes.generated.h"

/**
 * DT에서 설정하는 장비 능력치 정의.
 * 실제로 굴린 결과는 개별 아이템 데이터에 별도로 저장합니다.
 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHItemStatDefinitionStruct
{
	GENERATED_BODY()

	// 장착 GE에서 사용하는 Set By Caller 태그.
	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Equipment Stats")
	FGameplayTag StatTag;

	// UI에 표시할 능력치 이름. 예: 공격력
	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Equipment Stats")
	FText DisplayName;

	// 장비가 기본으로 제공하는 수치.
	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Equipment Stats")
	float BaseValue = 0.0f;

	// 랜덤 추가값의 최솟값. 음수도 허용합니다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Equipment Stats")
	int32 MinBonus = 0;

	// 랜덤 추가값의 최댓값. MinBonus 이상으로 설정합니다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Equipment Stats")
	int32 MaxBonus = 0;
	
	
};

// 장비 생성 시 확정된 능력치 추가값 하나.
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHItemStatRollStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Item Stats")
	FGameplayTag StatTag;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Item Stats")
	int32 Bonus = 0;
};

// 인벤토리의 개별 장비에 연결된 옵션 기록.
// 이 기록이 존재하면 옵션 연결이 완료된 상태입니다.
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHItemInstanceStatsStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Item Stats")
	FGuid InstanceId;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Item Stats")
	FName DefinitionId;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Item Stats")
	TArray<FWHItemStatRollStruct> Rolls;
};

	// UI는 Text를 그대로 표시할 수 있음.
	// 필요 시, BaseValue / Bonus / FinalValue도 개별적으로 사용할 수 있음.
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHItemStatDisplayStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Item Stats")
	FGameplayTag StatTag;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Item Stats")
	FText DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Item Stats")
	float BaseValue = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Item Stats")
	int32 Bonus = 0;

		// bReady가 true일 때만 확정된 합계.
	UPROPERTY(BlueprintReadOnly, Category = "WH|Item Stats")
	float FinalValue = 0.0f;

		// 정상적인 추가값 0과 옵션 기록이 없는 상태를 구분.
	UPROPERTY(BlueprintReadOnly, Category = "WH|Item Stats")
	bool bReady = false;

		// 예: 공격력 15(+4), 공격력 15(-2)
	UPROPERTY(BlueprintReadOnly, Category = "WH|Item Stats")
	FText Text;
};