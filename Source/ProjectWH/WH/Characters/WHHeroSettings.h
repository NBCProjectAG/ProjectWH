#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "UObject/PrimaryAssetId.h"
#include "WHHeroSettings.generated.h"

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "WH Hero"))
class PROJECTWH_API UWHHeroSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** 아직 영웅을 안 골랐거나(에디터에서 맵 바로 실행 등) 서버가 받은 영웅이 잘못됐을 때 쓰는 영웅 */
	UPROPERTY(Config, EditAnywhere, Category = "Hero", meta = (AllowedTypes = "WHHeroData"))
	FPrimaryAssetId DefaultHero;

	/** 직업 선택 화면 카드 순서 (출시 안 된 직업 포함) */
	UPROPERTY(Config, EditAnywhere, Category = "Hero", meta = (AllowedTypes = "WHHeroData"))
	TArray<FPrimaryAssetId> HeroList;
};
