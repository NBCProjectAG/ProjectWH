#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WHCombatSettings.generated.h"

class UCameraShakeBase;

/**
 * 프로젝트 설정 → Game → WH Combat. 전투 공통 연출 규칙.
 * 화면 흔들림은 5단계로 미리 정해 두고, 스킬·투사체 BP는 "몇 단계"만 고른다 (0 = 안 흔듦).
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "WH Combat"))
class PROJECTWH_API UWHCombatSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** 모든 단계가 같이 쓰는 흔들림. 단계는 세기(배율)만 다르다 */
	UPROPERTY(Config, EditAnywhere, Category = "Camera Shake")
	TSoftClassPtr<UCameraShakeBase> ShakeClass;

	/** 1~5단계 세기. [0] = 1단계 */
	UPROPERTY(Config, EditAnywhere, Category = "Camera Shake", EditFixedSize)
	TArray<float> ShakeLevelScales = { 0.5f, 1.0f, 2.0f, 3.2f, 5.0f };

	/** 이 거리 안에서는 그 단계 세기 그대로 */
	UPROPERTY(Config, EditAnywhere, Category = "Camera Shake", meta = (ClampMin = "0.0", Units = "cm"))
	float ShakeInnerRadius = 800.0f;

	/** 여기서 0이 되도록 줄어든다 */
	UPROPERTY(Config, EditAnywhere, Category = "Camera Shake", meta = (ClampMin = "0.0", Units = "cm"))
	float ShakeOuterRadius = 3000.0f;

	/** ShakeClass를 처음 쓸 때 로드해 붙들어 둔다 (GC가 내리지 않게) */
	UPROPERTY(Transient)
	TSubclassOf<UCameraShakeBase> LoadedShakeClass;
};
