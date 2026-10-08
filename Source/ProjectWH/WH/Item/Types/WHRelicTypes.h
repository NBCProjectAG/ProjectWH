// WHRelicTypes.h

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "WHRelicTypes.generated.h"

UENUM(BlueprintType)
enum class EWHRelicConsumptionPolicy : uint8
{
	Keep UMETA(DisplayName = "발동 후 유지"),

	RemoveAfterActivationLimit
		UMETA(DisplayName = "발동 횟수 소진 시 파괴")
};

// 착용 요청 시 소비하여 해금할 장비 부위.
UENUM(BlueprintType)
enum class EWHRelicEquipmentUnlockType : uint8
{
	None UMETA(DisplayName = "없음"),
	Accessory UMETA(DisplayName = "악세서리 슬롯"),
	Feet UMETA(DisplayName = "신발 슬롯"),
	Hands UMETA(DisplayName = "장갑 슬롯")
};


// 아이템 담당 코드가 감지하고 GE로 적용하는 유물 옵션. 기존 GE 기반 유물은 기본값으로 유지됩니다.
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHRelicRuntimeSettings
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bReplaceOwnedEffects = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bDashOnly = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float OtherStatsMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float LifeStealPercent = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float KillMoveSpeedPercent = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float KillAttackPowerPerStack = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float KillDefensePerStack = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float KillBuffDuration = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 MaxKillStacks = 5;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float AuraRadius = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float AuraAttackPowerReductionPercent = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float AuraDamagePerSecond = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float AuraDefenseReduction = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float DashDamageMultiplier = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float DashRecoilPercent = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float ProjectileConversionMultiplierPerExtra = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float AttackPowerMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float AttackPowerBonus = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float DefenseBonus = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float MaxHealthBonus = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) float ConditionalDefenseBonus = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FGameplayTag ConditionalDefenseTag;
};

/**
 * 같은 효과 DA를 공유하는 유물별 설정.
 * DT_WHRelics의 각 행에서 설정한다.
 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHRelicDefinitionSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Relic", meta = (DataTableImportOptional))
	FWHRelicRuntimeSettings Runtime;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Relic")
	EWHRelicConsumptionPolicy ConsumptionPolicy =
		EWHRelicConsumptionPolicy::Keep;
	
	// true이면 착용 요청 시 이 유물을 소비하고 보너스 착용칸을 해금합니다.
	// 이미 해금되어 있다면 소비하지 않습니다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Relic",
		meta = (DisplayName = "착용 시 보너스 유물 슬롯 해금"))
	bool bUnlockBonusSlotOnEquip = false;
	
	// None이 아니면 착용 요청 시 해당 장비 슬롯을 해금합니다.
	// 이미 열린 슬롯이면 유물을 소비하지 않습니다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Relic",
		meta = (DisplayName = "착용 시 해금할 장비 슬롯"))
	EWHRelicEquipmentUnlockType EquipmentSlotUnlock =
		EWHRelicEquipmentUnlockType::None;
	
	UPROPERTY(EditAnywhere,	BlueprintReadOnly,	Category = "WH|Relic",	meta = (ClampMin = "1"))
	int32 MaxSuccessfulActivations = 1;

	/**
	 * 같은 효과 구조에서 유물별로 달라지는 수치.
	 * 범위, 피해량, 필요 적중 횟수 등에 사용한다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Relic")
	TMap<FGameplayTag, float> EffectMagnitudeOverrides;
};
