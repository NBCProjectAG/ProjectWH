//WHSetSynergyTypes.h

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameplayEffect.h"
#include "GameplayTagContainer.h"
#include "WHSetSynergyTypes.generated.h"

// Row Name이 세트 시너지 ID입니다.
// 장비의 SetSynergyPoints에서 같은 이름을 사용합니다.
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHSetSynergyRowStruct : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Set Synergy")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Set Synergy", meta = (MultiLine = "true"))
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Set Synergy", meta = (ClampMin = "1"))
	int32 RequiredPoints = 10;

	// 유지형 효과를 사용합니다.
	// Infinite / No Stacking / Period 0.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Set Synergy")
	TSoftClassPtr<UGameplayEffect> GameplayEffect;

	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Set Synergy", meta = (ClampMin = "1.0"))
	float EffectLevel = 1.0f;

	// GE가 SetByCaller를 사용할 때만 입력합니다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Set Synergy")
	TMap<FGameplayTag, float> SetByCallerMagnitudes;
};

// 서버에서 계산한 결과를 소유 클라이언트의 UI에 전달합니다.
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHSetSynergyStateStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Set Synergy")
	FName SynergyId = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Set Synergy")
	FText DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Set Synergy")
	FText Description;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Set Synergy")
	int32 Points = 0;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Set Synergy")
	int32 RequiredPoints = 10;

	// 기준 충족뿐 아니라 GE 적용에도 성공했는지 나타냅니다.
	UPROPERTY(BlueprintReadOnly, Category = "WH|Set Synergy")
	bool bActive = false;
};