//WHItemRarityStyle.h

#pragma once

#include "CoreMinimal.h"
#include "WH/Item/Types/WHItemRarityType.h"

namespace WHItemRarityStyle
{
	inline FLinearColor GetBaseColor(EWHItemRarityType Rarity)
	{
		switch (Rarity)
		{
		case EWHItemRarityType::Common:
			return FLinearColor(0.55f, 0.55f, 0.55f, 1.0f);

		case EWHItemRarityType::Uncommon:
			return FLinearColor(0.20f, 0.80f, 0.25f, 1.0f);

		case EWHItemRarityType::Rare:
			return FLinearColor(0.15f, 0.45f, 1.00f, 1.0f);

		case EWHItemRarityType::Epic:
			return FLinearColor(0.65f, 0.25f, 0.95f, 1.0f);

		case EWHItemRarityType::Legendary:
			return FLinearColor(1.00f, 0.65f, 0.10f, 1.0f);

		default:
			return FLinearColor::White;
		}
	}

	inline FLinearColor GetNameColor(
		EWHItemRarityType Rarity,
		int64 TotalBonus)
	{
		const FLinearColor BaseColor = GetBaseColor(Rarity);

		if (TotalBonus > 0)
		{
			return FLinearColor(
				BaseColor.R * 0.72f,
				BaseColor.G * 0.72f,
				BaseColor.B * 0.72f,
				BaseColor.A);
		}

		if (TotalBonus < 0)
		{
			return FLinearColor(
				FMath::Lerp(BaseColor.R, 1.0f, 0.45f),
				FMath::Lerp(BaseColor.G, 1.0f, 0.45f),
				FMath::Lerp(BaseColor.B, 1.0f, 0.45f),
				BaseColor.A);
		}

		return BaseColor;
	}
}