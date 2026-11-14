#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WHDungeonSettings.generated.h"

class UWHDungeonConfigData;

/** 런에 쓰는 던전 설정. 서버는 층을 만들 때, 클라는 런 시작 로딩화면(1층 지역 이름)에 쓴다 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "WH Dungeon"))
class PROJECTWH_API UWHDungeonSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** 지역 목록과 공통 던전 설정 (/Game/WH/PCG/Data/DA_WHDungeonConfig). 테스트용 게임 모드는 DungeonConfigOverride로 바꾼다 */
	UPROPERTY(Config, EditAnywhere, Category = "Dungeon")
	TSoftObjectPtr<UWHDungeonConfigData> DungeonConfig;

	/** 런 시작 카드(1층)의 지역 이름·문구. 에셋을 올리지 않고 에셋 레지스트리 태그에서 읽는다. 못 찾으면 false */
	bool GetFirstRegionText(FText& OutName, FText& OutLore) const;
};
