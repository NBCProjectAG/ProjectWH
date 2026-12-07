#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WHRecordSettings.generated.h"

class UDataTable;

/**
 * 프로젝트 설정 → Game → WH Records. 기록(도감/업적) 판정에 쓰는 표들.
 * 결과 화면/기록 보관소 UI도 이름·아이콘을 이 표에서 찾는다.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "WH Records"))
class PROJECTWH_API UWHRecordSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UWHRecordSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** 모든 아이템 (행 = FWHItemDefinitionRowStruct, Category로 유물/장비/소모품 도감 분류) */
	UPROPERTY(Config, EditAnywhere, Category = "Tables")
	TSoftObjectPtr<UDataTable> ItemTable;

	/** 증강 노드 표들 (행 이름 = 증강 도감 키) */
	UPROPERTY(Config, EditAnywhere, Category = "Tables")
	TArray<TSoftObjectPtr<UDataTable>> AugmentTables;

	/** 증강 도감에서 빼는 행 (지금 게임에 없는 원소, 융합 마법 강화판). 도감 칸·진행도·업적 비율 모두에서 빠진다 */
	UPROPERTY(Config, EditAnywhere, Category = "Tables")
	TArray<FName> HiddenAugments;

	/** 몬스터 도감 (행 = FWHMonsterDefinitionRowStruct) */
	UPROPERTY(Config, EditAnywhere, Category = "Tables")
	TSoftObjectPtr<UDataTable> MonsterTable;

	/** 업적 (행 = FWHAchievementRowStruct) */
	UPROPERTY(Config, EditAnywhere, Category = "Tables")
	TSoftObjectPtr<UDataTable> AchievementTable;

	/** 시드 탭에 남기는 최근 판 수 */
	UPROPERTY(Config, EditAnywhere, Category = "Records", meta = (ClampMin = "1"))
	int32 RecentRunCount = 3;
};
