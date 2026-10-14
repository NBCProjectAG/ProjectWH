#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "GameplayTagContainer.h"
#include "WHUISettings.generated.h"

class UInputAction;
class UTexture2D;
class UUserWidget;

/** 적 머리 위 체력바 모양과 표시 조건 */
USTRUCT()
struct FWHEnemyBarSettingsStruct
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Layout")
	FVector2D BarSize = FVector2D(110.0f, 9.0f);

	/** 금테 두께 */
	UPROPERTY(EditAnywhere, Category = "Layout", meta = (ClampMin = "0.0"))
	float FrameThickness = 1.0f;

	UPROPERTY(EditAnywhere, Category = "Layout", meta = (ClampMin = "1.0"))
	float DebuffIconSize = 22.0f;

	UPROPERTY(EditAnywhere, Category = "Layout", meta = (ClampMin = "1"))
	int32 DebuffCountFontSize = 15;

	UPROPERTY(EditAnywhere, Category = "Layout", meta = (ClampMin = "0"))
	int32 DebuffCountOutlineSize = 2;

	/** 디버프 아이콘끼리 간격 */
	UPROPERTY(EditAnywhere, Category = "Layout", meta = (ClampMin = "0.0"))
	float DebuffSpacing = 6.0f;

	/** 캡슐 꼭대기에서 바 아래쪽까지 높이 */
	UPROPERTY(EditAnywhere, Category = "Layout", meta = (Units = "cm"))
	float HeadOffset = 35.0f;

	UPROPERTY(EditAnywhere, Category = "Color")
	FLinearColor FrameColor = FLinearColor(0.85f, 0.68f, 0.30f, 0.9f);

	UPROPERTY(EditAnywhere, Category = "Color")
	FLinearColor BackgroundColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.6f);

	UPROPERTY(EditAnywhere, Category = "Color")
	FLinearColor HealthColor = FLinearColor(0.80f, 0.08f, 0.08f, 1.0f);

	/** 피해 잔상 */
	UPROPERTY(EditAnywhere, Category = "Color")
	FLinearColor TrailColor = FLinearColor(1.0f, 1.0f, 1.0f, 0.85f);

	/** 마지막으로 맞은 뒤 이만큼 보인다 (디버프가 남아 있으면 계속 보임) */
	UPROPERTY(EditAnywhere, Category = "Behavior", meta = (ClampMin = "0.0", Units = "s"))
	float ShowSecondsAfterHit = 5.0f;

	/** 카메라에서 이보다 먼 적은 안 그린다 */
	UPROPERTY(EditAnywhere, Category = "Behavior", meta = (ClampMin = "0.0", Units = "cm"))
	float MaxDrawDistance = 4000.0f;

	/** 피해 잔상이 따라 내려오는 속도 (클수록 빠름) */
	UPROPERTY(EditAnywhere, Category = "Behavior", meta = (ClampMin = "0.0"))
	float TrailInterpSpeed = 3.0f;
};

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

	/** 적 체력바 위에 띄울 디버프 (태그 개수 = 스택 수). 여기 있는 태그만 표시 */
	UPROPERTY(Config, EditAnywhere, Category = "Icons", meta = (Categories = "State.Debuff"))
	TMap<FGameplayTag, TSoftObjectPtr<UTexture2D>> EnemyDebuffIcons;

	UPROPERTY(Config, EditAnywhere, Category = "Enemy Bars")
	FWHEnemyBarSettingsStruct EnemyBars;
};
