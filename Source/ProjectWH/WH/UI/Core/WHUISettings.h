#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Fonts/SlateFontInfo.h"
#include "WHUISettings.generated.h"

class UInputAction;
class UFont;
class UMaterialInterface;
class UTexture2D;
class UUserWidget;
class UWHFloorLoadingWidget;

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

	/** 마지막으로 맞거나 디버프가 늘어난 뒤 이만큼 보인다 (디버프가 남아 있으면 계속 보임) */
	UPROPERTY(EditAnywhere, Category = "Behavior", meta = (ClampMin = "0.0", Units = "s"))
	float ShowSecondsAfterHit = 5.0f;

	/** 카메라에서 이보다 먼 적은 안 그린다 */
	UPROPERTY(EditAnywhere, Category = "Behavior", meta = (ClampMin = "0.0", Units = "cm"))
	float MaxDrawDistance = 4000.0f;

	/** 피해 잔상이 따라 내려오는 속도 (클수록 빠름) */
	UPROPERTY(EditAnywhere, Category = "Behavior", meta = (ClampMin = "0.0"))
	float TrailInterpSpeed = 3.0f;
};

/** 머리 위 전투 숫자 (입힌 피해 / 치명타 / 받은 피해 / 회복) */
USTRUCT()
struct FWHCombatTextSettingsStruct
{
	GENERATED_BODY()

	/** 비워 두면 엔진 기본 굵은 글꼴. 크기는 아래 FontSize가 정한다 */
	UPROPERTY(EditAnywhere, Category = "Font")
	FSlateFontInfo Font;

	UPROPERTY(EditAnywhere, Category = "Font", meta = (ClampMin = "1"))
	int32 FontSize = 22;

	UPROPERTY(EditAnywhere, Category = "Font", meta = (ClampMin = "1"))
	int32 CriticalFontSize = 30;

	UPROPERTY(EditAnywhere, Category = "Font", meta = (ClampMin = "0"))
	int32 OutlineSize = 2;

	UPROPERTY(EditAnywhere, Category = "Color")
	FLinearColor OutlineColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.9f);

	UPROPERTY(EditAnywhere, Category = "Color")
	FLinearColor DamageDealtColor = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Color")
	FLinearColor CriticalDealtColor = FLinearColor(1.0f, 0.82f, 0.10f, 1.0f);

	UPROPERTY(EditAnywhere, Category = "Color")
	FLinearColor DamageTakenColor = FLinearColor(0.95f, 0.12f, 0.12f, 1.0f);

	UPROPERTY(EditAnywhere, Category = "Color")
	FLinearColor HealColor = FLinearColor(0.25f, 0.95f, 0.35f, 1.0f);

	/** 회복 숫자 앞에 붙는 글자 ("+120") */
	UPROPERTY(EditAnywhere, Category = "Text")
	FString HealPrefix = TEXT("+");

	/** 캡슐 꼭대기에서 숫자가 처음 뜨는 높이 */
	UPROPERTY(EditAnywhere, Category = "Layout", meta = (Units = "cm"))
	float HeadOffset = 20.0f;

	/** 같은 자리에 겹치지 않게 처음 위치를 흩는 범위 (화면 픽셀, ±) */
	UPROPERTY(EditAnywhere, Category = "Layout")
	FVector2D RandomOffset = FVector2D(30.0f, 10.0f);

	/** 사라질 때까지 위로 떠오르는 거리 (화면 픽셀) */
	UPROPERTY(EditAnywhere, Category = "Layout", meta = (ClampMin = "0.0"))
	float RiseDistance = 60.0f;

	/** 클수록 처음에 빨리 떠오르고 끝에서 느려진다 (1 = 일정한 속도) */
	UPROPERTY(EditAnywhere, Category = "Layout", meta = (ClampMin = "1.0"))
	float RiseEaseExponent = 2.0f;

	UPROPERTY(EditAnywhere, Category = "Behavior", meta = (ClampMin = "0.05", Units = "s"))
	float Lifetime = 0.9f;

	/** 전체 시간 중 이 비율이 지나면 흐려지기 시작한다 */
	UPROPERTY(EditAnywhere, Category = "Behavior", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FadeStartFraction = 0.6f;

	/** 치명타 숫자가 처음에 이만큼 커졌다가 PopTime 동안 원래 크기로 줄어든다 */
	UPROPERTY(EditAnywhere, Category = "Behavior", meta = (ClampMin = "1.0"))
	float CriticalPopScale = 1.6f;

	UPROPERTY(EditAnywhere, Category = "Behavior", meta = (ClampMin = "0.0", Units = "s"))
	float PopTime = 0.12f;

	/** 카메라에서 이보다 먼 숫자는 안 그린다 */
	UPROPERTY(EditAnywhere, Category = "Behavior", meta = (ClampMin = "0.0", Units = "cm"))
	float MaxDrawDistance = 4000.0f;

	/** 한 화면에 동시에 뜨는 최대 개수. 넘치면 가장 오래된 숫자부터 지운다 */
	UPROPERTY(EditAnywhere, Category = "Behavior", meta = (ClampMin = "1"))
	int32 MaxCount = 40;
};

/** 상호작용 대상 위에 뜨는 안내 */
USTRUCT()
struct FWHInteractionPromptSettingsStruct
{
	GENERATED_BODY()

	/** 안내 모양 (Interaction 뷰모델에 바인딩된 WBP). 아래쪽 가운데가 대상 머리 위에 붙는다 */
	UPROPERTY(EditAnywhere, Category = "Widget")
	TSoftClassPtr<UUserWidget> WidgetClass;

	/** 대상 몸 꼭대기에서 안내 아래쪽까지 높이 */
	UPROPERTY(EditAnywhere, Category = "Layout", meta = (Units = "cm"))
	float HeightOffset = 30.0f;
};

/** 체력바 위 버프·디버프 아이콘 줄 (적 체력바, 내 HUD, 파티원 공통) */
USTRUCT()
struct FWHStatusIconSettingsStruct
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Layout", meta = (ClampMin = "1.0"))
	float IconSize = 30.0f;

	/** 아이콘끼리 간격 */
	UPROPERTY(EditAnywhere, Category = "Layout", meta = (ClampMin = "0.0"))
	float Spacing = 8.0f;

	/** 버프/디버프 구분 테두리 두께 */
	UPROPERTY(EditAnywhere, Category = "Layout", meta = (ClampMin = "0.0"))
	float FrameThickness = 1.5f;

	/** 스택 숫자 글꼴 (굵기는 Bold로 쓴다). 비워 두면 엔진 기본 글꼴 */
	UPROPERTY(EditAnywhere, Category = "Layout")
	TSoftObjectPtr<UFont> CountFont;

	UPROPERTY(EditAnywhere, Category = "Layout", meta = (ClampMin = "1"))
	int32 CountFontSize = 10;

	UPROPERTY(EditAnywhere, Category = "Layout", meta = (ClampMin = "0"))
	int32 CountOutlineSize = 2;

	/** 스택 숫자 위치 (아이콘 오른쪽 아래 모서리에서 안쪽으로) */
	UPROPERTY(EditAnywhere, Category = "Layout")
	FMargin CountOffset = FMargin(0.0f, 0.0f, 2.0f, 0.0f);

	/** 아이콘 뒤 바탕 (테두리 안쪽) */
	UPROPERTY(EditAnywhere, Category = "Color")
	FLinearColor BackgroundColor = FLinearColor(0.02f, 0.02f, 0.03f, 0.85f);

	UPROPERTY(EditAnywhere, Category = "Color")
	FLinearColor BuffFrameColor = FLinearColor(0.85f, 0.68f, 0.30f, 1.0f);

	UPROPERTY(EditAnywhere, Category = "Color")
	FLinearColor DebuffFrameColor = FLinearColor(0.75f, 0.10f, 0.10f, 1.0f);

	/** 남은 시간 게이지 (UI 머티리얼, StartTime·Duration 파라미터). 시간이 지난 만큼 덮는다 */
	UPROPERTY(EditAnywhere, Category = "Timer")
	TSoftObjectPtr<UMaterialInterface> TimerMaterial;
};

/** 스테이지(장) 하나: 이름과 몇 층 동안 이어지는지. 로딩화면의 스테이지 이름이 여기서 나온다 */
USTRUCT()
struct FWHStageSettingsStruct
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Stage")
	FText Name;

	UPROPERTY(EditAnywhere, Category = "Stage", meta = (ClampMin = "1"))
	int32 FloorCount = 2;

	/** 층 이동 로딩화면 하단 문구. 비워 두면 안 보인다 */
	UPROPERTY(EditAnywhere, Category = "Stage")
	FText Lore;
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

	/** 런 결과 (Modal 레이어, RunResult 뷰모델). 결과가 기록되면 매니저가 띄운다 */
	UPROPERTY(Config, EditAnywhere, Category = "Widgets")
	TSoftClassPtr<UUserWidget> RunResultWidgetClass;

	/** 허브 파티 보드 (Modal 레이어, PartyBoard 뷰모델). 파티 보드를 상호작용하면 매니저가 띄운다 */
	UPROPERTY(Config, EditAnywhere, Category = "Widgets")
	TSoftClassPtr<UUserWidget> PartyBoardWidgetClass;

	/** 대기실 (Modal 레이어, Lobby 뷰모델). L_Lobby의 기본 화면 */
	UPROPERTY(Config, EditAnywhere, Category = "Widgets")
	TSoftClassPtr<UUserWidget> LobbyRoomWidgetClass;

	/** 파티 보드 방 목록이 적어도 이만큼 줄을 채운다 (남는 줄은 "빈 세션") */
	UPROPERTY(Config, EditAnywhere, Category = "Party Board", meta = (ClampMin = "0"))
	int32 PartyBoardMinSessionRows = 4;

	/** 새 공략조 인원 버튼 1인 ~ 이 값 (처음엔 이 값이 골라져 있다) */
	UPROPERTY(Config, EditAnywhere, Category = "Party Board", meta = (ClampMin = "1", ClampMax = "3"))
	int32 PartyBoardMaxPlayers = 3;

	/**
	 * 솔로 출시용 임시 잠금: 파티 보드(비석)를 누르면 방 목록 대신 바로 솔로 등반 확인창 (UWHRunStartPromptWidget).
	 * 멈춘 런이 있으면 이어 하기 / 포기, 없으면 등반 / 취소. 멀티를 다시 열 때 끈다.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Party Board")
	bool bSoloOnly = true;

	/** 등반 확인창 글꼴 (Light / Medium 타입페이스). 비워 두면 엔진 기본 글꼴 */
	UPROPERTY(Config, EditAnywhere, Category = "Party Board")
	TSoftObjectPtr<UFont> RunStartPromptFont;

	/** 스킬 슬롯에 조작 키를 표시할 때 찾는 입력 액션 (키 변경을 따라감) */
	UPROPERTY(Config, EditAnywhere, Category = "Input")
	TSoftObjectPtr<UInputAction> Skill1InputAction;

	UPROPERTY(Config, EditAnywhere, Category = "Input")
	TSoftObjectPtr<UInputAction> Skill2InputAction;

	/** 스테이지 목록 (위에서부터 순서대로). 1층부터 FloorCount 층씩 이어 붙인다 */
	UPROPERTY(Config, EditAnywhere, Category = "Loading")
	TArray<FWHStageSettingsStruct> Stages;

	/** 층 이동 로딩화면 위젯 (WHFloorLoadingWidget 상속) */
	UPROPERTY(Config, EditAnywhere, Category = "Loading")
	TSoftClassPtr<UWHFloorLoadingWidget> FloorLoadingWidgetClass;

	/** 층이 속한 스테이지. 목록을 넘어선 층은 마지막 스테이지, 목록이 비면 nullptr */
	const FWHStageSettingsStruct* FindStage(int32 Floor) const
	{
		int32 Remaining = Floor;
		for (const FWHStageSettingsStruct& Stage : Stages)
		{
			Remaining -= Stage.FloorCount;
			if (Remaining <= 0)
			{
				return &Stage;
			}
		}
		return Stages.IsEmpty() ? nullptr : &Stages.Last();
	}

	/** 스킬 슬롯 아이콘 (TODO: 원소별 아이콘이 생기면 원소에 따라 바꾸기) */
	UPROPERTY(Config, EditAnywhere, Category = "Icons")
	TSoftObjectPtr<UTexture2D> Skill1Icon;

	UPROPERTY(Config, EditAnywhere, Category = "Icons")
	TSoftObjectPtr<UTexture2D> Skill2Icon;

	UPROPERTY(Config, EditAnywhere, Category = "Enemy Bars")
	FWHEnemyBarSettingsStruct EnemyBars;

	UPROPERTY(Config, EditAnywhere, Category = "Combat Text")
	FWHCombatTextSettingsStruct CombatText;

	UPROPERTY(Config, EditAnywhere, Category = "Interaction Prompt")
	FWHInteractionPromptSettingsStruct InteractionPrompt;

	/** 어떤 GE를 띄울지·아이콘은 GE 에셋의 WH Status Icon 컴포넌트에서 정한다 */
	UPROPERTY(Config, EditAnywhere, Category = "Status Icons")
	FWHStatusIconSettingsStruct StatusIcons;
};
