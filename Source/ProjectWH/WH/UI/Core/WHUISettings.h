#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WHUISettings.generated.h"

class UInputAction;
class UTexture2D;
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

	/** 증강·원소 선택 카드 (Menu 레이어). 후보가 오면 매니저가 띄운다 */
	UPROPERTY(Config, EditAnywhere, Category = "Widgets")
	TSoftClassPtr<UUserWidget> AugmentSelectWidgetClass;

	/** 스킬 슬롯에 조작 키를 표시할 때 찾는 입력 액션 (키 변경을 따라감) */
	UPROPERTY(Config, EditAnywhere, Category = "Input")
	TSoftObjectPtr<UInputAction> Skill1InputAction;

	UPROPERTY(Config, EditAnywhere, Category = "Input")
	TSoftObjectPtr<UInputAction> Skill2InputAction;

	/** 스킬 슬롯 아이콘 (TODO: 원소별 아이콘이 생기면 원소에 따라 바꾸기) */
	UPROPERTY(Config, EditAnywhere, Category = "Icons")
	TSoftObjectPtr<UTexture2D> Skill1Icon;

	UPROPERTY(Config, EditAnywhere, Category = "Icons")
	TSoftObjectPtr<UTexture2D> Skill2Icon;
};
