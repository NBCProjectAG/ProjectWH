#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectUIData.h"
#include "WHStatusEffectUIData.generated.h"

class UTexture2D;

UENUM(BlueprintType)
enum class EWHStatusEffectType : uint8
{
	Buff,
	Debuff,
};

/**
 * GE 에셋 → Components에 넣으면 그 GE가 체력바 위에 아이콘으로 뜬다. 안 넣은 GE는 안 뜬다.
 * 스택 수(bShowStackCount를 켠 GE만), 지속시간형 GE는 남은 시간 게이지가 같이 나온다 (클라가 UWHStatusEffectComponent의 복제 목록에서 이 컴포넌트를 찾아 띄운다).
 */
UCLASS(DisplayName = "WH Status Icon")
class PROJECTWH_API UWHStatusEffectUIData : public UGameplayEffectUIData
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Category = "Status")
	TSoftObjectPtr<UTexture2D> Icon;

	UPROPERTY(EditDefaultsOnly, Category = "Status")
	EWHStatusEffectType Type = EWHStatusEffectType::Buff;

	/** 스택 수를 숫자로 띄운다 (2부터). 스택이 실제로 쌓이는 GE만 켠다. 덮어쓰기만 하는 GE(물약 등)는 끈다 */
	UPROPERTY(EditDefaultsOnly, Category = "Status")
	bool bShowStackCount = false;
};
