#pragma once

#include "CoreMinimal.h"

namespace WHRelicRuntimeMath
{
	inline float ActualDamage(float OldHealth, float NewHealth)
	{
		return FMath::Max(0.f, OldHealth - FMath::Max(0.f, NewHealth));
	}
	inline float ConversionMultiplier(float BaseMultiplier, float PerExtra, float UnrestrictedCount)
	{
		const int32 Extra = FMath::Max(0, FMath::FloorToInt(UnrestrictedCount) - 1);
		return FMath::Max(0.f, BaseMultiplier + PerExtra * Extra);
	}
	inline int32 AddKillStack(int32 Current, int32 Limit)
	{
		return FMath::Clamp(Current + 1, 1, FMath::Max(1, Limit));
	}
}
