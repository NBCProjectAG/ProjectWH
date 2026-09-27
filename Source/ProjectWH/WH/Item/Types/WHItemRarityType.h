// WHItemRarityType.h

#pragma once

#include "CoreMinimal.h"
#include "WHItemRarityType.generated.h"

	// 아이템 등급.
UENUM(BlueprintType)
enum class EWHItemRarityType : uint8
{
	Common		UMETA(DisplayName = "일반"),
	Uncommon	UMETA(DisplayName = "고급"),
	Rare		UMETA(DisplayName = "희귀"),
	Epic		UMETA(DisplayName = "영웅"),
	Legendary	UMETA(DisplayName = "전설")
};
