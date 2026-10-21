#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "WHMonsterStatRowStruct.generated.h"

/**
 * 몬스터 능력치 표 한 줄 (DT_WHMonsterStats). RowName = 몬스터 BP의 StatRowName.
 * 체력·공격력은 절대값이 아니라 "그 층 같은 등급 표준 몬스터"의 배율 (표준값 = CT_WHMonsterFloorScaling).
 * 설계: ProjectWH-Docs/gameplay/COMBAT_DAMAGE_BALANCE_DESIGN.md
 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHMonsterStatRowStruct : public FTableRowBase
{
	GENERATED_BODY()

	/** DT_WHMonsterGrades에서 같은 GradeTag 줄을 찾는다 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Monster", meta = (Categories = "Monster.Grade"))
	FGameplayTag GradeTag;

	/** 1.0 = 그 층 같은 등급 표준 체력 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Monster", meta = (ClampMin = "0.0"))
	float HealthScale = 1.f;

	/** 1.0 = 그 층 같은 등급 표준 공격력 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Monster", meta = (ClampMin = "0.0"))
	float AttackScale = 1.f;

	/** 받는 피해 감소 (0.2 = 20% 덜 받음) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Monster", meta = (ClampMin = "0.0", ClampMax = "0.9"))
	float DamageReduction = 0.f;

	/** 기획 메모 (게임에 안 나옴) */
	UPROPERTY(EditAnywhere, Category = "WH|Monster")
	FString Notes;
};

/** 몬스터 등급 표 한 줄 (DT_WHMonsterGrades). 일반/정예/보스마다 다른 규칙 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHMonsterGradeRowStruct : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Monster", meta = (Categories = "Monster.Grade"))
	FGameplayTag GradeTag;

	/** CT_WHMonsterFloorScaling에서 이 등급 표준 체력 줄 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Monster")
	FName HealthCurveRow;

	/** CT_WHMonsterFloorScaling에서 이 등급 표준 공격력 줄 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Monster")
	FName AttackCurveRow;

	/** 플레이어 1명 늘 때마다 체력 +N배 (3인 = 1 + 2N) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Monster", meta = (ClampMin = "0.0"))
	float PartyHealthPerExtraPlayer = 0.5f;
};
