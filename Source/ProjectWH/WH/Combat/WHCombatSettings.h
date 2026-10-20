#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "GameplayTagContainer.h"
#include "WHCombatSettings.generated.h"

class UCameraShakeBase;
class UGameplayEffect;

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

	/**
	 * 투사체 크기 1~10단계: 보이는 지름 (cm). [0] = 1단계. 투사체 BP는 "몇 단계"만 고르고,
	 * 이펙트가 원래 몇 cm로 보이는지(VFXNativeDiameter)만 적어 두면 이 크기에 맞게 키우거나 줄인다. 강화는 단계를 올린다
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Size Levels", EditFixedSize)
	TArray<float> ProjectileDiameters = { 30.f, 40.f, 60.f, 80.f, 110.f, 160.f, 220.f, 320.f, 450.f, 620.f };

	/** 폭발 범위 1~10단계: 반지름 (cm). [0] = 1단계 */
	UPROPERTY(Config, EditAnywhere, Category = "Size Levels", EditFixedSize)
	TArray<float> ExplosionRadii = { 100.f, 150.f, 200.f, 250.f, 300.f, 400.f, 500.f, 650.f, 800.f, 1000.f };

	/** 경직 GE: 붙어 있는 동안 State.Debuff.Staggered를 준다. 지속시간은 StaggerDurationTag SetByCaller로 받는다 */
	UPROPERTY(Config, EditAnywhere, Category = "Stagger")
	TSoftClassPtr<UGameplayEffect> StaggerEffect;

	UPROPERTY(Config, EditAnywhere, Category = "Stagger", meta = (Categories = "SetByCaller"))
	FGameplayTag StaggerDurationTag;

	/**
	 * 경직 휘청임 세기 1~4단계: 상체에 주는 물리 힘. [0] = 1단계. 경직을 거는 스킬은 "몇 단계"만 고른다
	 * (0 = 몬스터 BP의 StaggerImpulseStrength). 단계는 경직 GE의 레벨로 전달된다
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Stagger", EditFixedSize)
	TArray<float> StaggerImpulseLevels = { 600.f, 1000.f, 1500.f, 2000.f };

	/** 회피 중에 피해를 막았을 때 캐릭터가 자기 ASC에 보내는 이벤트 (AWHCharacter::OnDamageDodged). 회피 GA가 받으면 퍼펙트 회피 */
	UPROPERTY(Config, EditAnywhere, Category = "Dodge", meta = (Categories = "Event"))
	FGameplayTag AttackDodgedEventTag;

	/** StaggerEffect를 처음 쓸 때 로드해 붙들어 둔다 (GC가 내리지 않게) */
	UPROPERTY(Transient)
	TSubclassOf<UGameplayEffect> LoadedStaggerEffect;

	/** 단계(1~10, 넘으면 끝 값)의 지름. 0 이하면 0 */
	float GetProjectileDiameter(int32 Level) const { return GetLevelValue(ProjectileDiameters, Level); }

	/** 단계(1~10, 넘으면 끝 값)의 반지름. 0 이하면 0 */
	float GetExplosionRadius(int32 Level) const { return GetLevelValue(ExplosionRadii, Level); }

	/** 단계(1~4, 넘으면 끝 값)의 경직 세기. 0 이하면 0 */
	float GetStaggerImpulse(int32 Level) const { return GetLevelValue(StaggerImpulseLevels, Level); }

private:
	static float GetLevelValue(const TArray<float>& Values, int32 Level)
	{
		return Level > 0 && Values.Num() > 0 ? Values[FMath::Min(Level, Values.Num()) - 1] : 0.f;
	}
};
