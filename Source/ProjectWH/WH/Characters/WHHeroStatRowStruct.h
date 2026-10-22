#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "WHHeroStatRowStruct.generated.h"

/**
 * 영웅 능력치 표 한 줄 (DT_WHHeroStats). RowName = UWHHeroData::StatRowName.
 * 몬스터와 달리 층 배율 없이 절대값. 서버가 스폰할 때 능력치 기본값으로 넣는다 (AWHCharacter::InitializeHeroStats).
 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHHeroStatRowStruct : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Hero", meta = (ClampMin = "1.0"))
	float MaxHealth = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Hero", meta = (ClampMin = "0.0"))
	float MaxMana = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Hero", meta = (ClampMin = "0.0"))
	float AttackPower = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Hero", meta = (ClampMin = "0.0"))
	float Defense = 0.f;

	/** 1.0 = 기본 속도 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Hero", meta = (ClampMin = "0.0"))
	float AttackSpeed = 1.f;

	/** 걷기 속도(cm/초). 캐릭터 무브먼트 MaxWalkSpeed가 이 능력치를 따라간다 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Hero", meta = (ClampMin = "0.0"))
	float MoveSpeed = 0.f;

	/** 0.05 = 5% */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Hero", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float CriticalChance = 0.f;

	/** 치명타 피해 배율 (1.5 = 1.5배) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Hero", meta = (ClampMin = "1.0"))
	float CriticalDamage = 1.f;

	/** 기획 메모 (게임에 안 나옴) */
	UPROPERTY(EditAnywhere, Category = "WH|Hero")
	FString Notes;
};
