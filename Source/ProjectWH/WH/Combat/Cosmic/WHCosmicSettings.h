#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WHCosmicStatics.h"
#include "WH/Core/WHSettingsAssetUtils.h"
#include "WHCosmicSettings.generated.h"

class UGameplayEffect;

/**
 * 프로젝트 설정 → Game → WH Cosmic. 별가루(질량) 공통 규칙.
 * 별가루 지속시간·최대 스택은 MassEffectClass GE 에셋에서 조절한다.
 * 스킬·증강마다 다른 값(맞을 때 쌓는 양, 당기는 힘 등)은 각 액터 BP에 있다.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "WH Cosmic"))
class PROJECTWH_API UWHCosmicSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** 별가루 스택 GE (스택형, 지속시간 있음) */
	UPROPERTY(Config, EditAnywhere, Category = "Mass")
	TSoftClassPtr<UGameplayEffect> MassEffectClass;

	/** 별가루가 이만큼 쌓이면 붕괴 */
	UPROPERTY(Config, EditAnywhere, Category = "Mass", meta = (ClampMin = "1"))
	int32 CollapseThreshold = 5;

	/** 펄서 공명(두 스킬 모두 펄서)일 때의 붕괴 기준 */
	UPROPERTY(Config, EditAnywhere, Category = "Mass", meta = (ClampMin = "1"))
	int32 PulsarResonanceCollapseThreshold = 3;

	/** 붕괴한 적은 이 시간 동안 별가루가 안 쌓인다 (이웃끼리 서로 붕괴시키는 무한 연쇄 방지) */
	UPROPERTY(Config, EditAnywhere, Category = "Mass", meta = (ClampMin = "0.0", Units = "s"))
	float CollapseImmunitySeconds = 3.0f;

	/** 붕괴 시 CollapseThreshold를 넘은 별가루 1스택당 붕괴 피해 증가율 (0.1 = +10%) */
	UPROPERTY(Config, EditAnywhere, Category = "Mass", meta = (ClampMin = "0.0"))
	float CollapseDamageBonusPerExtraMass = 0.1f;

	/** 붕괴 피해 증가율 상한 (0.5 = +50%) */
	UPROPERTY(Config, EditAnywhere, Category = "Mass", meta = (ClampMin = "0.0"))
	float CollapseDamageBonusMax = 0.5f;

	/** 끌어당길 때 중심에서 이 거리 안으로는 더 당기지 않는다 */
	UPROPERTY(Config, EditAnywhere, Category = "Pull", meta = (ClampMin = "0.0", Units = "cm"))
	float PullStopDistance = 30.0f;

	/** 끌어당김(붕괴·장판·블랙홀 탄) 갱신 간격. 작을수록 부드럽고 서버 부담이 크다 */
	UPROPERTY(Config, EditAnywhere, Category = "Pull", meta = (ClampMin = "0.01", Units = "s"))
	float PullTickSeconds = 0.05f;

	/** T3 최후 증강 노드 (증강 DT 행 이름 → 최후 종류). 스킬1·스킬2 따로 */
	UPROPERTY(Config, EditAnywhere, Category = "Fate")
	TMap<FName, EWHCosmicFateType> Skill1FateNodes;

	UPROPERTY(Config, EditAnywhere, Category = "Fate")
	TMap<FName, EWHCosmicFateType> Skill2FateNodes;

	/**
	 * MassEffectClass를 불러서 잡아 둔다. 소프트 참조만으로는 GC가 BP 클래스를 내려 버려
	 * (데디 서버 등) 전투 중에 다시 불러오게 된다. 설정 CDO는 GC 루트라 여기 두면 안 내려간다.
	 */
	TSubclassOf<UGameplayEffect> GetMassEffectClass()
	{
		if (!LoadedMassEffectClass || LoadedMassEffectClass != MassEffectClass.Get())
		{
			LoadedMassEffectClass = WHKeepSettingsAsset(MassEffectClass.LoadSynchronous());
		}
		return LoadedMassEffectClass;
	}

private:
	UPROPERTY(Transient)
	TSubclassOf<UGameplayEffect> LoadedMassEffectClass;
};
