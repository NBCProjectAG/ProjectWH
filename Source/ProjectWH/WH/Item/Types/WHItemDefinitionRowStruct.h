// WHItemDefinitionRowStruct.h

#pragma once

#include "CoreMinimal.h"
#include "GridInventoryTypes.h"
#include "GameplayTagContainer.h"
#include "WH/Item/Data/WHItemDefinitionDataAsset.h"
#include "WH/Item/Types/WHItemRarityType.h"
#include "WH/Item/Types/WHItemCategoryType.h"
#include "WH/Item/Types/WHRelicTypes.h"
#include "WH/Item/Types/WHItemStatTypes.h"
#include "WHItemDefinitionRowStruct.generated.h"

class UStaticMesh;

UENUM(BlueprintType)
enum class EWHItemPriceMode : uint8
{
	Profile,
	Direct
};

	// Row Name이 아이템 ID.
	// 이름, 아이콘, 크기, 스택, 회전, 장비 슬롯은 부모 구조체에.
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHItemDefinitionRowStruct : public FGridItemDefinition
{
	GENERATED_BODY()
	
		// DT 표에서 ItemID 바로 옆에 보여줄 이름.
		// 실제 이름은 기존 DisplayName에서 자동으로 복사.
	UPROPERTY(VisibleAnywhere, Category = "WH|Item",
		meta = (DisplayName = "게임상 이름", DataTableImportOptional))
	FText ItemNamePreview;

	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Item", meta = (MultiLine = "true"))
	FText Description;

	// 선택 대사/인용문. 비워 두면 툴팁에서 줄과 여백을 숨깁니다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Item",
		meta = (MultiLine = "true", DataTableImportOptional))
	FText FlavorText;

	// 툴팁 표시 전용 효과/발동 조건. 실제 효과 수치는 기존 효과 데이터에서 관리합니다.
	// 장비 기본 능력치는 EquipmentStats로 표시하므로 이 문구를 중복 표시하지 않습니다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Item",
		meta = (MultiLine = "true", DataTableImportOptional))
	FText EffectDescription;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Item")
	EWHItemRarityType Rarity = EWHItemRarityType::Common;

		// 유물/장비/소모품. 통계와 도감 탭 분류에 쓴다 (통합 표에선 출신 표를 알 수 없어서).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Item")
	EWHItemCategoryType Category = EWHItemCategoryType::None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Appearance")
	TSoftObjectPtr<UStaticMesh> WorldDropMesh;

		// 상인에게 팔 때 받는 골드(1개당). 0이면 팔 수 없음.
		// 직접 가격 모드에서만 쓰는 최종 판매가. 0이면 판매 불가.
	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Price",
		meta = (
			ClampMin = "0",
			EditCondition =
				"PriceMode == EWHItemPriceMode::Direct",
			EditConditionHides))
	int32 SellPrice = 0;

		// 이 아이템이 사용할 공통 Fragment 조합.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Definition")
	TSoftObjectPtr<UWHItemDefinitionDataAsset> ItemDefinition;

		// 사용 효과에 전달할 아이템별 수치.
		// 같은 태그가 Fragment에도 있으면 이 값을 우선.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Use")
	TMap<FGameplayTag, float> UseEffectMagnitudeOverrides;
	
	// 장비별 기본 수치와 랜덤 추가값 범위.
	// 같은 StatTag는 배열 안에서 한 번만 등록합니다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly,	Category = "WH|Equipment",
		meta = (TitleProperty = "DisplayName",EditCondition ="EquipmentType != EGridEquipmentSlot::None",EditConditionHides))
	TArray<FWHItemStatDefinitionStruct> EquipmentStats;
	
	
	// 착용 시 합산되는 세트 시너지 점수.
	// Key는 DT_WHSetSynergies의 Row Name.
	// 점수 자체가 능력치로 적용되는 것은 아님. +3 +4 +3 = 10 으로 10을 채워야 능력치 됨.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Set Synergy")
	TMap<FName, int32> SetSynergyPoints;
	
	
		// 유물 Fragment를 사용하는 행에서만 적용되는 개별 유물 설정.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Relic")
	FWHRelicDefinitionSettings RelicSettings;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly,
	Category = "WH|Price")
	EWHItemPriceMode PriceMode = EWHItemPriceMode::Direct;

	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Price",
		meta = ( EditCondition =	"PriceMode == EWHItemPriceMode::Profile",	EditConditionHides))
	FName PriceProfileId;
	
		// CSV Import / Reimport 직후 이름을 갱신.
	virtual void OnPostDataImport(
		const UDataTable* InDataTable,
		const FName InRowName,
		TArray<FString>& OutCollectedImportProblems) override
	{
		FGridItemDefinition::OnPostDataImport( InDataTable, InRowName, OutCollectedImportProblems);

		ItemNamePreview = DisplayName;
	}

		// 에디터에서 DT를 수정하거나 Composite DT가 갱신될 때도 동기화.
	virtual void OnDataTableChanged(const UDataTable* InDataTable, const FName InRowName) override
	{
		FGridItemDefinition::OnDataTableChanged(InDataTable, InRowName);

		ItemNamePreview = DisplayName;
	}
};
