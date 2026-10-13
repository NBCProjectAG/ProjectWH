#pragma once

#include "CoreMinimal.h"
#include "WHMonsterPoisonSettings.generated.h"

UENUM(BlueprintType)
enum class EWHMonsterPoisonDamageBasis : uint8
{
	InitialCurrentHealth,
	InitialMaxHealth,
	FlatPerTick
};

/** Same PoisonId shares stacks across sources. Different IDs run independently. */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHMonsterPoisonSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison")
	FName PoisonId = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(ClampMin="0.01"))
	float Duration = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(ClampMin="0.01"))
	float Interval = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison")
	EWHMonsterPoisonDamageBasis DamageBasis = EWHMonsterPoisonDamageBasis::InitialCurrentHealth;
	/** Fraction of the initial health snapshot per tick; ignored for FlatPerTick. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(ClampMin="0"))
	float TickFraction = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(ClampMin="0"))
	float FlatTickDamage = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(ClampMin="1"))
	int32 MaxStacks = 10;
	/** Disabled: remain at MaxStacks and keep refreshing the duration. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison")
	bool bBurstAtMaxStacks = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(ClampMin="0", ClampMax="1"))
	float BurstMaxHealthFraction = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(ClampMin="0", ClampMax="1"))
	float SlowFraction = 0.f;

	bool IsValid() const
	{
		return !PoisonId.IsNone() && FMath::IsFinite(Duration) && Duration >= .01f
			&& FMath::IsFinite(Interval) && Interval >= .01f && Interval <= Duration
			&& FMath::IsFinite(TickFraction) && TickFraction >= 0.f
			&& FMath::IsFinite(FlatTickDamage) && FlatTickDamage >= 0.f && MaxStacks >= 1
			&& FMath::IsFinite(BurstMaxHealthFraction) && BurstMaxHealthFraction >= 0.f && BurstMaxHealthFraction <= 1.f
			&& FMath::IsFinite(SlowFraction) && SlowFraction >= 0.f && SlowFraction <= 1.f;
	}
};
