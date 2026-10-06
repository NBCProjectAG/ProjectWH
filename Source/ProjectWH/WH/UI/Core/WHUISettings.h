#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WHUISettings.generated.h"

class UUserWidget;

/**
 * 프로젝트 설정 → Game → WH UI. UI 매니저가 띄우는 위젯 클래스를 한 곳에서 지정한다.
 * C++에 에셋 경로를 하드코딩하지 않는다.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "WH UI"))
class PROJECTWH_API UWHUISettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** 상시 HUD (Game 레이어) */
	UPROPERTY(Config, EditAnywhere, Category = "Widgets")
	TSoftClassPtr<UUserWidget> HUDWidgetClass;
};
