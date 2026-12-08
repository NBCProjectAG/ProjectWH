#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "GameplayTagContainer.h"
#include "WHCombatSettings.generated.h"

class UCameraShakeBase;
class UCurveTable;
class UDataTable;
class UGameplayEffect;
class USoundBase;

/** 맞는 소리 한 종류의 소리들. 맞을 때마다 하나를 무작위로 고른다 */
USTRUCT(BlueprintType)
struct FWHHitSoundSetStruct
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Sound")
	TArray<TSoftObjectPtr<USoundBase>> Sounds;
};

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

	/** 내 공격이 적에게 맞을 때 나에게만 나는 기본 소리 (전투 숫자와 같은 때). 종류별 소리는 HitSounds */
	UPROPERTY(Config, EditAnywhere, Category = "Sound")
	TSoftObjectPtr<USoundBase> HitDealtSound;

	/** 타격 표 줄의 맞는 소리 종류별 소리 (여러 개면 맞을 때마다 하나를 무작위로). 표에 없는 종류·빈 종류는 HitDealtSound */
	UPROPERTY(Config, EditAnywhere, Category = "Sound", meta = (Categories = "Damage.HitSound"))
	TMap<FGameplayTag, FWHHitSoundSetStruct> HitSounds;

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

	/**
	 * 회피 중 적 근접 공격 판정(UWHMonsterWeaponHitbox)이 열려 있고 그 상자에서 이 거리 안이면 맞지 않아도 퍼펙트 회피.
	 * 피하면서 멀어져 무기가 아예 안 닿아도 인정된다. 0이면 실제로 막은 피해만 인정
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Dodge", meta = (ClampMin = "0.0", Units = "cm"))
	float PerfectDodgeNearMissDistance = 100.f;

	/** 회피가 끝난 뒤에도 이 시간 동안은 위 근접 판정을 인정한다 (조금 일찍 누른 경우) */
	UPROPERTY(Config, EditAnywhere, Category = "Dodge", meta = (ClampMin = "0.0", Units = "s"))
	float PerfectDodgeLateGraceSeconds = 0.15f;

	/** 근접 판정 검사 간격 (회피 중에만 돈다) */
	UPROPERTY(Config, EditAnywhere, Category = "Dodge", meta = (ClampMin = "0.01", Units = "s"))
	float PerfectDodgeCheckInterval = 0.03f;

	/** StaggerEffect를 처음 쓸 때 로드해 붙들어 둔다 (GC가 내리지 않게) */
	UPROPERTY(Transient)
	TSubclassOf<UGameplayEffect> LoadedStaggerEffect;

	/**
	 * 몬스터 독 아이콘 GE. 키 = 독 종류 ID (FWHMonsterPoisonSettings::PoisonId). 독이 걸려 있는 동안 붙어서 체력바 위 아이콘을 띄운다.
	 * GE는 지속시간형 + 스택형으로 만들고 WH Status Icon을 단다. 지속시간·스택은 독 쪽에서 넣는다. 표에 없는 독은 아이콘 없음
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Status Icons")
	TMap<FName, TSoftClassPtr<UGameplayEffect>> PoisonStatusEffects;

	/** PoisonStatusEffects를 처음 쓸 때 로드해 붙들어 둔다 (GC가 내리지 않게) */
	UPROPERTY(Transient)
	TMap<FName, TSubclassOf<UGameplayEffect>> LoadedPoisonStatusEffects;

	/** 밴시 저주비 아이콘 GE. 저주비에 노출된 동안 붙는다 (무한형 + WH Status Icon) */
	UPROPERTY(Config, EditAnywhere, Category = "Status Icons")
	TSoftClassPtr<UGameplayEffect> BansheeRainStatusEffect;

	/** BansheeRainStatusEffect를 처음 쓸 때 로드해 붙들어 둔다 (GC가 내리지 않게) */
	UPROPERTY(Transient)
	TSubclassOf<UGameplayEffect> LoadedBansheeRainStatusEffect;

	/** 능력(GA) 밖에서 타격 표 줄로 피해를 줄 때 쓰는 피해 GE (보스 패턴 액터·컴포넌트). FWHCombatStatics::ApplyRowDamage */
	UPROPERTY(Config, EditAnywhere, Category = "Damage")
	TSoftClassPtr<UGameplayEffect> RowDamageEffect;

	/** RowDamageEffect를 처음 쓸 때 로드해 붙들어 둔다 (GC가 내리지 않게) */
	UPROPERTY(Transient)
	TSubclassOf<UGameplayEffect> LoadedRowDamageEffect;

	/** 타격 표 (FWHDamageRowStruct). 피해 하나 = 한 줄 */
	UPROPERTY(Config, EditAnywhere, Category = "Damage", meta = (RequiredAssetDataTags = "RowStructure=/Script/ProjectWH.WHDamageRowStruct"))
	TSoftObjectPtr<UDataTable> DamageTable;

	/** 몬스터 능력치 표 (FWHMonsterStatRowStruct) */
	UPROPERTY(Config, EditAnywhere, Category = "Damage", meta = (RequiredAssetDataTags = "RowStructure=/Script/ProjectWH.WHMonsterStatRowStruct"))
	TSoftObjectPtr<UDataTable> MonsterStatTable;

	/** 몬스터 등급 표 (FWHMonsterGradeRowStruct) */
	UPROPERTY(Config, EditAnywhere, Category = "Damage", meta = (RequiredAssetDataTags = "RowStructure=/Script/ProjectWH.WHMonsterGradeRowStruct"))
	TSoftObjectPtr<UDataTable> MonsterGradeTable;

	/** 영웅 능력치 표 (FWHHeroStatRowStruct). 줄 이름 = UWHHeroData::StatRowName */
	UPROPERTY(Config, EditAnywhere, Category = "Damage", meta = (RequiredAssetDataTags = "RowStructure=/Script/ProjectWH.WHHeroStatRowStruct"))
	TSoftObjectPtr<UDataTable> HeroStatTable;

	/** 층별 곡선: 등급별 표준 체력·공격력 줄 + 방어 상수 줄. 가로축 = 층 */
	UPROPERTY(Config, EditAnywhere, Category = "Damage")
	TSoftObjectPtr<UCurveTable> FloorScalingCurves;

	/** FloorScalingCurves에서 플레이어 방어 상수 K 줄. 받는 피해 = K ÷ (K + 방어) */
	UPROPERTY(Config, EditAnywhere, Category = "Damage")
	FName DefenseConstantCurveRow = TEXT("DefenseConstant");

	/** 곡선이 없을 때 쓰는 방어 상수 */
	UPROPERTY(Config, EditAnywhere, Category = "Damage", meta = (ClampMin = "1.0"))
	float DefaultDefenseConstant = 100.f;

	/** 피해 흔들림 폭. 0.05 = 맞을 때마다 ±5% 안에서 무작위 (숫자가 매번 똑같이 떨어지지 않게) */
	UPROPERTY(Config, EditAnywhere, Category = "Damage", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float DamageVariance = 0.05f;

	/** 최종 피해 최소값 (때렸는데 0이 나오지 않게) */
	UPROPERTY(Config, EditAnywhere, Category = "Damage", meta = (ClampMin = "0.0"))
	float MinimumDamage = 1.f;

	/** 표들을 처음 쓸 때 로드해 붙들어 둔다 */
	UPROPERTY(Transient)
	TObjectPtr<UDataTable> LoadedDamageTable;

	UPROPERTY(Transient)
	TObjectPtr<UDataTable> LoadedMonsterStatTable;

	UPROPERTY(Transient)
	TObjectPtr<UDataTable> LoadedMonsterGradeTable;

	UPROPERTY(Transient)
	TObjectPtr<UDataTable> LoadedHeroStatTable;

	UPROPERTY(Transient)
	TObjectPtr<UCurveTable> LoadedFloorScalingCurves;

	UDataTable* GetDamageTable();
	UDataTable* GetMonsterStatTable();
	UDataTable* GetMonsterGradeTable();
	UDataTable* GetHeroStatTable();

	/** 층(1부터)의 곡선 값. 곡선이나 줄이 없으면 Fallback */
	float GetFloorCurveValue(FName RowName, int32 Floor, float Fallback);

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
