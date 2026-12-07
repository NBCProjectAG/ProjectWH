#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Fonts/SlateFontInfo.h"
#include "GameplayTagContainer.h"
#include "InputCoreTypes.h"
#include "Layout/Margin.h"
#include "Styling/SlateBrush.h"
#include "WH/Item/Types/WHItemRarityType.h"
#include "WH/PCG/WHRoomTypes.h"
#include "WHUISettings.generated.h"

class UInputAction;
class UInputMappingContext;
class UMediaSource;
class UFont;
class UMaterialInterface;
class USoundBase;
class USoundClass;
class USoundMix;
class UTexture2D;
class UUserWidget;
class UWHFloorLoadingWidget;

/** 메인 메뉴 한 줄이 하는 일 */
UENUM()
enum class EWHMainMenuActionType : uint8
{
	StartGame,
	OpenSettings,
	OpenCredits,
	OpenRecordArchive,
	Quit
};

/** 메인 메뉴 한 줄 (위에서부터 순서대로) */
USTRUCT()
struct FWHMainMenuItemSettingsStruct
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Main Menu")
	FText Label;

	UPROPERTY(EditAnywhere, Category = "Main Menu")
	EWHMainMenuActionType Action = EWHMainMenuActionType::StartGame;

	/** 끄면 흐리게 보이고 선택·실행이 안 된다 (화면이 아직 없는 메뉴) */
	UPROPERTY(EditAnywhere, Category = "Main Menu")
	bool bEnabled = true;
};

/** 설정 화면 (키 설정 / 사운드 / 화면) */
USTRUCT()
struct FWHSettingsScreenSettingsStruct
{
	GENERATED_BODY()

	/** 키 설정 목록을 만드는 IMC. 폰이 없는 메인 화면에서도 목록이 나오게 화면을 열 때 입력 사용자 설정에 등록한다 */
	UPROPERTY(EditAnywhere, Category = "Keys")
	TSoftObjectPtr<UInputMappingContext> KeyBindingMappingContext;

	/** 키 버튼에 보일 글자. 없는 키는 엔진 표시 이름 */
	UPROPERTY(EditAnywhere, Category = "Keys")
	TMap<FKey, FText> KeyDisplayNames;

	/** IMC에 있어도 키 설정 목록에 안 보일 동작 (쓰지 않을 기능) */
	UPROPERTY(EditAnywhere, Category = "Keys")
	TArray<TSoftObjectPtr<UInputAction>> HiddenKeyBindingActions;

	UPROPERTY(EditAnywhere, Category = "Mouse", meta = (ClampMin = "0.01"))
	float LookSensitivityMin = 0.1f;

	UPROPERTY(EditAnywhere, Category = "Mouse", meta = (ClampMin = "0.01"))
	float LookSensitivityMax = 3.0f;

	UPROPERTY(EditAnywhere, Category = "Mouse", meta = (ClampMin = "0.01"))
	float LookSensitivityStep = 0.05f;

	/** 사용자 음량을 거는 믹스. 아래 클래스 볼륨을 이 믹스의 클래스 덮어쓰기로 바꾼다 */
	UPROPERTY(EditAnywhere, Category = "Sound")
	TSoftObjectPtr<USoundMix> UserVolumeSoundMix;

	/** 전체 음량. 나머지 셋의 부모 클래스 */
	UPROPERTY(EditAnywhere, Category = "Sound")
	TSoftObjectPtr<USoundClass> MasterSoundClass;

	UPROPERTY(EditAnywhere, Category = "Sound")
	TSoftObjectPtr<USoundClass> MusicSoundClass;

	UPROPERTY(EditAnywhere, Category = "Sound")
	TSoftObjectPtr<USoundClass> SFXSoundClass;

	UPROPERTY(EditAnywhere, Category = "Sound")
	TSoftObjectPtr<USoundClass> UISoundClass;

	/** 해상도·화면 모드를 바꾼 뒤 확인을 안 누르면 이만큼 지나 이전 설정으로 돌아간다 */
	UPROPERTY(EditAnywhere, Category = "Screen", meta = (ClampMin = "1.0", Units = "s"))
	float VideoConfirmSeconds = 10.0f;
};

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

	/** 안내가 올라갈 수 있는 최대 높이 (플레이어 발밑 기준). 키 큰 대상에 다가가도 안내가 화면 위로 나가지 않게 한다 */
	UPROPERTY(EditAnywhere, Category = "Layout", meta = (Units = "cm", ClampMin = "0.0"))
	float MaxHeightAboveFeet = 180.0f;

	/** 안내가 화면 가장자리에서 떨어져 있을 최소 거리 */
	UPROPERTY(EditAnywhere, Category = "Layout", meta = (ClampMin = "0.0"))
	float ScreenEdgeMargin = 24.0f;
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

/** 지도에 보이는 방 종류 하나 (아이콘·툴팁) */
USTRUCT()
struct FWHFloorMapRoomDisplayStruct
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Room")
	FText Name;

	/** 툴팁 설명 */
	UPROPERTY(EditAnywhere, Category = "Room")
	FText Description;

	/** 흰색 아이콘 (상태별 색을 Tint로 입힌다) */
	UPROPERTY(EditAnywhere, Category = "Room")
	TSoftObjectPtr<UTexture2D> Icon;

	/** 큰 원 (시작·포탈·보스) */
	UPROPERTY(EditAnywhere, Category = "Room")
	bool bLargeNode = false;
};

/** 지도 노드 상태 하나의 모양 (현재 위치 / 지나온 방 / 갈 수 있는 방 / 아직 못 간 방 / 고르지 않은 방) */
USTRUCT()
struct FWHFloorMapNodeStyleStruct
{
	GENERATED_BODY()

	/** 범례 글자, 노드 접근성 이름("<방 이름>, <상태>")에도 쓴다 */
	UPROPERTY(EditAnywhere, Category = "Node")
	FText Label;

	/** 링 세로 그라데이션: 위 0% / 40% / 70% / 아래 100% */
	UPROPERTY(EditAnywhere, Category = "Ring")
	FLinearColor RingTop = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Ring")
	FLinearColor RingUpper = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Ring")
	FLinearColor RingLower = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Ring")
	FLinearColor RingBottom = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Ring", meta = (ClampMin = "0.0"))
	float RingWidth = 3.0f;

	UPROPERTY(EditAnywhere, Category = "Icon")
	FLinearColor IconColor = FLinearColor::White;

	/** 바깥 빛 (알파 = 세기). 알파 0이면 없음 */
	UPROPERTY(EditAnywhere, Category = "Glow")
	FLinearColor GlowColor = FLinearColor::Transparent;

	UPROPERTY(EditAnywhere, Category = "Glow", meta = (ClampMin = "0.0"))
	float GlowBlur = 0.0f;

	/** 0보다 크면 이 주기로 빛이 GlowBlur·GlowColor.A ↔ PulseGlowBlur·PulseGlowAlpha 사이를 오간다 */
	UPROPERTY(EditAnywhere, Category = "Glow", meta = (ClampMin = "0.0", Units = "s"))
	float PulseSeconds = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Glow", meta = (ClampMin = "0.0"))
	float PulseGlowBlur = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Glow", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PulseGlowAlpha = 0.0f;

	/** 노드 전체 불투명도 */
	UPROPERTY(EditAnywhere, Category = "Node", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Opacity = 1.0f;

	UPROPERTY(EditAnywhere, Category = "Node")
	bool bShadow = true;

	/** 현재 위치 노드 왼쪽 삼각 표시 */
	UPROPERTY(EditAnywhere, Category = "Node")
	bool bMarker = false;
};

/** 지도 선 상태 하나의 모양 (지나온 길 / 갈 수 있는 길 / 아직 안 간 길 / 끊긴 길) */
USTRUCT()
struct FWHFloorMapLineStyleStruct
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Line", meta = (ClampMin = "0.0"))
	float Thickness = 3.0f;

	UPROPERTY(EditAnywhere, Category = "Line")
	FLinearColor Color = FLinearColor::White;

	/** 선 전체 불투명도 */
	UPROPERTY(EditAnywhere, Category = "Line", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Opacity = 1.0f;

	/** 빛 (알파 = 세기). 알파 0이면 없음 */
	UPROPERTY(EditAnywhere, Category = "Glow")
	FLinearColor GlowColor = FLinearColor::Transparent;

	UPROPERTY(EditAnywhere, Category = "Glow", meta = (ClampMin = "0.0"))
	float GlowBlur = 0.0f;

	/** 점선: 밝은 칸 DashLength + 어두운 칸 GapLength(알파 GapAlpha). DashCycleSeconds마다 한 칸씩 진행 방향으로 흐른다 */
	UPROPERTY(EditAnywhere, Category = "Dash")
	bool bDashed = false;

	UPROPERTY(EditAnywhere, Category = "Dash", meta = (ClampMin = "0.0"))
	float DashLength = 14.0f;

	UPROPERTY(EditAnywhere, Category = "Dash", meta = (ClampMin = "0.0"))
	float GapLength = 8.0f;

	UPROPERTY(EditAnywhere, Category = "Dash", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GapAlpha = 0.2f;

	UPROPERTY(EditAnywhere, Category = "Dash", meta = (ClampMin = "0.0", Units = "s"))
	float DashCycleSeconds = 0.8f;
};

/** 맵 이동 로딩화면 카드의 글씨 (런 시작 1층 카드와 같은 자리). 비운 칸은 안 보인다 */
USTRUCT()
struct FWHLevelLoadingCardStruct
{
	GENERATED_BODY()

	/** 큰 제목 (층 카드의 "1층" 자리) */
	UPROPERTY(EditAnywhere, Category = "Loading")
	FText Title;

	/** 제목 아래 (층 카드의 지역 이름 자리) */
	UPROPERTY(EditAnywhere, Category = "Loading")
	FText Subtitle;

	/** 하단 문구 */
	UPROPERTY(EditAnywhere, Category = "Loading", meta = (MultiLine = true))
	FText Lore;
};

/**
 * Tab 층 지도 (UWHFloorMapWidget). 명세: ProjectWH-Docs/ui/MINIMAP.md. 1920×1080 기준 UMG 단위.
 * 색 기본값은 명세 값 그대로다.
 */
USTRUCT()
struct FWHFloorMapSettingsStruct
{
	GENERATED_BODY()

	FWHFloorMapSettingsStruct();

	/** 여닫기 입력 (지도가 떠 있으면 게임 입력이 막혀서 창이 직접 받아 닫는다). 키캡 글자도 이 입력의 키 */
	UPROPERTY(EditAnywhere, Category = "Input")
	TSoftObjectPtr<UInputAction> ToggleAction;

	/** 방 종류 → 모양 (지도 노드와 포탈 위 다음 방 아이콘이 같이 쓴다) */
	UPROPERTY(EditAnywhere, Category = "Rooms")
	TMap<EWHRoomType, FWHFloorMapRoomDisplayStruct> RoomTypes;

	/** 미지로 가린 방 (목록에 없는 종류도 이걸로 보인다) */
	UPROPERTY(EditAnywhere, Category = "Rooms")
	FWHFloorMapRoomDisplayStruct UnknownRoom;

	/** 클리어한 방 노드 위에 덮는 자국. 노드 지름 = 한 변인 정사각형으로 그린다. 비우면 안 그린다 */
	UPROPERTY(EditAnywhere, Category = "Rooms")
	TSoftObjectPtr<UTexture2D> ClearedMark;

	/** 자국을 찍는 방 종류. 휴식·시작·포탈처럼 들어가자마자 클리어되는 방은 넣지 않는다 */
	UPROPERTY(EditAnywhere, Category = "Rooms")
	TArray<EWHRoomType> ClearedMarkRoomTypes = { EWHRoomType::Normal, EWHRoomType::Gimmick, EWHRoomType::Boss };

	/** 노드 (링·안쪽 원·빛·그림자). M_WHUI_MapNode */
	UPROPERTY(EditAnywhere, Category = "Materials")
	TSoftObjectPtr<UMaterialInterface> NodeMaterial;

	/** 선 (빛·점선 흐름). M_WHUI_MapLine */
	UPROPERTY(EditAnywhere, Category = "Materials")
	TSoftObjectPtr<UMaterialInterface> LineMaterial;

	/** 창 배경·테두리. M_WHUI_MapFrame */
	UPROPERTY(EditAnywhere, Category = "Materials")
	TSoftObjectPtr<UMaterialInterface> FrameMaterial;

	/** 제목 아래 구분선. M_WHUI_MapDivider */
	UPROPERTY(EditAnywhere, Category = "Materials")
	TSoftObjectPtr<UMaterialInterface> DividerMaterial;

	/** 현재 위치 삼각 표시. M_WHUI_MapMarker */
	UPROPERTY(EditAnywhere, Category = "Materials")
	TSoftObjectPtr<UMaterialInterface> MarkerMaterial;

	/** 제목. {0} = 지금 층 */
	UPROPERTY(EditAnywhere, Category = "Text")
	FText TitleFormat;

	UPROPERTY(EditAnywhere, Category = "Text")
	FText CloseLabel;

	UPROPERTY(EditAnywhere, Category = "Fonts")
	FSlateFontInfo TitleFont;

	/** 키캡·닫기·범례 */
	UPROPERTY(EditAnywhere, Category = "Fonts")
	FSlateFontInfo SmallFont;

	UPROPERTY(EditAnywhere, Category = "Fonts")
	FSlateFontInfo TooltipNameFont;

	UPROPERTY(EditAnywhere, Category = "Fonts")
	FSlateFontInfo TooltipDescriptionFont;

	// --- 창 ---

	UPROPERTY(EditAnywhere, Category = "Window")
	FVector2D WindowSize = FVector2D(864.0, 1004.0);

	UPROPERTY(EditAnywhere, Category = "Window")
	FLinearColor BackgroundTop;

	UPROPERTY(EditAnywhere, Category = "Window")
	FLinearColor BackgroundBottom;

	UPROPERTY(EditAnywhere, Category = "Window")
	FLinearColor BorderColor;

	/** 바깥 테두리와 안쪽 선 사이 */
	UPROPERTY(EditAnywhere, Category = "Window")
	FLinearColor BorderBandColor;

	UPROPERTY(EditAnywhere, Category = "Window")
	FLinearColor InnerLineColor;

	/** 안쪽 선이 바깥 테두리에서 들어간 거리 */
	UPROPERTY(EditAnywhere, Category = "Window", meta = (ClampMin = "0.0"))
	float InnerLineInset = 7.0f;

	// --- 머리 ---

	UPROPERTY(EditAnywhere, Category = "Header")
	float HeaderTop = 24.0f;

	UPROPERTY(EditAnywhere, Category = "Header")
	float HeaderSidePadding = 38.0f;

	UPROPERTY(EditAnywhere, Category = "Header")
	FLinearColor TitleColor;

	/** 제목 자간 (1/1000 em, 시안 6px @26pt ≈ 230) */
	UPROPERTY(EditAnywhere, Category = "Header")
	int32 TitleLetterSpacing = 230;

	UPROPERTY(EditAnywhere, Category = "Header")
	FVector2D TitleShadowOffset = FVector2D(0.0, 3.0);

	UPROPERTY(EditAnywhere, Category = "Header")
	FLinearColor TitleShadowColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.7f);

	UPROPERTY(EditAnywhere, Category = "Header")
	float KeycapHeight = 30.0f;

	UPROPERTY(EditAnywhere, Category = "Header")
	FMargin KeycapPadding = FMargin(10.0f, 0.0f);

	UPROPERTY(EditAnywhere, Category = "Header")
	FLinearColor KeycapBackground;

	UPROPERTY(EditAnywhere, Category = "Header")
	FLinearColor KeycapTextColor;

	/** 키캡과 "닫기" 사이 */
	UPROPERTY(EditAnywhere, Category = "Header")
	float KeycapGap = 8.0f;

	/** "닫기", 범례 글자 */
	UPROPERTY(EditAnywhere, Category = "Header")
	FLinearColor SubTextColor;

	UPROPERTY(EditAnywhere, Category = "Header")
	float DividerGap = 16.0f;

	UPROPERTY(EditAnywhere, Category = "Header")
	FVector2D DividerSize = FVector2D(756.0, 9.0);

	UPROPERTY(EditAnywhere, Category = "Header")
	FLinearColor DividerLineColor;

	UPROPERTY(EditAnywhere, Category = "Header")
	FLinearColor DividerDiamondColor;

	// --- 연결도 ---

	UPROPERTY(EditAnywhere, Category = "Graph")
	float GraphGap = 11.0f;

	UPROPERTY(EditAnywhere, Category = "Graph")
	FVector2D GraphSize = FVector2D(702.0, 797.0);

	/** 맨 아래 줄 노드 중심이 영역 아래에서 떨어진 거리 */
	UPROPERTY(EditAnywhere, Category = "Graph")
	float RowBottomMargin = 62.0f;

	UPROPERTY(EditAnywhere, Category = "Graph")
	float RowSpacing = 112.0f;

	UPROPERTY(EditAnywhere, Category = "Graph")
	float ColumnSpacing = 151.0f;

	UPROPERTY(EditAnywhere, Category = "Graph")
	float SmallNodeSize = 73.0f;

	UPROPERTY(EditAnywhere, Category = "Graph")
	float LargeNodeSize = 92.0f;

	/** 아이콘 크기 = 노드 지름 × 이 값 */
	UPROPERTY(EditAnywhere, Category = "Graph", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float IconScale = 0.58f;

	/** 노드 그림 영역이 원 바깥으로 더 잡는 여백 (빛·그림자가 잘리지 않게) */
	UPROPERTY(EditAnywhere, Category = "Graph", meta = (ClampMin = "0.0"))
	float NodeGlowPadding = 40.0f;

	/** 노드 안쪽 원: 방사형 그라데이션 (중심을 위로 40% 지점) */
	UPROPERTY(EditAnywhere, Category = "Graph")
	FLinearColor NodeInnerCenter;

	UPROPERTY(EditAnywhere, Category = "Graph")
	FLinearColor NodeInnerEdge;

	UPROPERTY(EditAnywhere, Category = "Graph")
	FLinearColor NodeShadowColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.7f);

	UPROPERTY(EditAnywhere, Category = "Graph")
	float NodeShadowOffset = 3.0f;

	UPROPERTY(EditAnywhere, Category = "Graph")
	float NodeShadowBlur = 5.0f;

	/** 선이 노드 가장자리에서 떨어지는 거리 */
	UPROPERTY(EditAnywhere, Category = "Graph")
	float LineGap = 5.0f;

	/** 선 그림 영역이 위아래로 더 잡는 여백 (빛이 잘리지 않게) */
	UPROPERTY(EditAnywhere, Category = "Graph", meta = (ClampMin = "0.0"))
	float LineGlowPadding = 16.0f;

	UPROPERTY(EditAnywhere, Category = "Graph")
	FVector2D MarkerSize = FVector2D(15.0, 19.0);

	/** 삼각 표시가 노드 왼쪽 가장자리에서 떨어진 거리 */
	UPROPERTY(EditAnywhere, Category = "Graph")
	float MarkerGap = 30.0f;

	UPROPERTY(EditAnywhere, Category = "Graph")
	FLinearColor MarkerColor;

	UPROPERTY(EditAnywhere, Category = "States")
	FWHFloorMapNodeStyleStruct CurrentNode;

	UPROPERTY(EditAnywhere, Category = "States")
	FWHFloorMapNodeStyleStruct VisitedNode;

	UPROPERTY(EditAnywhere, Category = "States")
	FWHFloorMapNodeStyleStruct AvailableNode;

	UPROPERTY(EditAnywhere, Category = "States")
	FWHFloorMapNodeStyleStruct LockedNode;

	UPROPERTY(EditAnywhere, Category = "States")
	FWHFloorMapNodeStyleStruct SkippedNode;

	UPROPERTY(EditAnywhere, Category = "States")
	FWHFloorMapLineStyleStruct TraveledLine;

	UPROPERTY(EditAnywhere, Category = "States")
	FWHFloorMapLineStyleStruct AvailableLine;

	UPROPERTY(EditAnywhere, Category = "States")
	FWHFloorMapLineStyleStruct LockedLine;

	UPROPERTY(EditAnywhere, Category = "States")
	FWHFloorMapLineStyleStruct BrokenLine;

	// --- 툴팁 ---

	UPROPERTY(EditAnywhere, Category = "Tooltip")
	float TooltipWidth = 227.0f;

	/** 노드 가장자리에서 옆으로 / 노드 중심에서 위로 */
	UPROPERTY(EditAnywhere, Category = "Tooltip")
	FVector2D TooltipOffset = FVector2D(16.0, 46.0);

	UPROPERTY(EditAnywhere, Category = "Tooltip")
	FMargin TooltipPadding = FMargin(14.0f, 10.0f);

	UPROPERTY(EditAnywhere, Category = "Tooltip")
	FLinearColor TooltipBackground;

	UPROPERTY(EditAnywhere, Category = "Tooltip")
	FLinearColor TooltipBorder;

	UPROPERTY(EditAnywhere, Category = "Tooltip")
	FLinearColor TooltipDividerColor;

	/** 이름 아래 구분선 위아래 간격 */
	UPROPERTY(EditAnywhere, Category = "Tooltip")
	float TooltipDividerSpacing = 6.0f;

	UPROPERTY(EditAnywhere, Category = "Tooltip")
	FLinearColor TooltipNameColor;

	UPROPERTY(EditAnywhere, Category = "Tooltip")
	FLinearColor TooltipDescriptionColor;

	// --- 포탈 위 다음 방 아이콘 (UWHPortalRoomIconComponent, 화면 공간) ---

	UPROPERTY(EditAnywhere, Category = "Portal Icon")
	FVector2D PortalIconSize = FVector2D(64.0, 64.0);

	UPROPERTY(EditAnywhere, Category = "Portal Icon")
	FLinearColor PortalIconColor = FLinearColor::White;

	/** 노드(없거나 미지면 nullptr) → 보일 모양. 목록에 없는 종류는 미지 모양 */
	const FWHFloorMapRoomDisplayStruct& GetRoomDisplay(const struct FWHFloorMapNodeStruct* Node) const;
};

/** 튜토리얼 목표 안내 (UWHTutorialObjectiveWidget) */
USTRUCT()
struct FWHTutorialSettingsStruct
{
	GENERATED_BODY()

	/** 왼쪽 위 목표 안내 위젯 (WBP_WHTutorialObjective). 튜토리얼 진행을 받기 전엔 숨어 있다 */
	UPROPERTY(EditAnywhere, Category = "Widget")
	TSoftClassPtr<UUserWidget> ObjectiveWidgetClass;

	/** 달성 체크 색 (complete) */
	UPROPERTY(EditAnywhere, Category = "Color")
	FLinearColor CompleteColor = FLinearColor(0.25f, 0.95f, 0.35f, 1.0f);

	/** 안내문 <Key>ESC</> 키캡 바탕 (T_WHUI_KeyCap, 9-slice) */
	UPROPERTY(EditAnywhere, Category = "Key Cap")
	FSlateBrush KeyCapBrush;

	UPROPERTY(EditAnywhere, Category = "Key Cap")
	FSlateFontInfo KeyCapFont;

	UPROPERTY(EditAnywhere, Category = "Key Cap")
	FLinearColor KeyCapTextColor = FLinearColor(0.863f, 0.799f, 0.672f, 1.0f);

	UPROPERTY(EditAnywhere, Category = "Key Cap")
	FMargin KeyCapPadding = FMargin(6.0f, 1.0f);

	/** 튜토리얼에서만 붙는 입력 매핑 (ESC → ExitAction) */
	UPROPERTY(EditAnywhere, Category = "Input")
	TSoftObjectPtr<UInputMappingContext> InputContext;

	UPROPERTY(EditAnywhere, Category = "Input")
	int32 InputPriority = 1;

	/** 마지막 단계(자유 연습)에서 튜토리얼을 마치는 입력 */
	UPROPERTY(EditAnywhere, Category = "Input")
	TSoftObjectPtr<UInputAction> ExitAction;
};

/** 기록 보관소 증강 탭의 묶음 하나 (공용 / 스킬 1 / 스킬 2). 위에서부터 순서대로 */
USTRUCT()
struct FWHArchiveAugmentGroupStruct
{
	GENERATED_BODY()

	/** 이 묶음에 넣을 증강 행의 SkillTag (Ability.Shared, Ability.Skill1 ...) */
	UPROPERTY(EditAnywhere, Category = "Record Archive")
	FGameplayTag SkillTag;

	/** 구역 제목 ("공용 강화", "스킬 1") */
	UPROPERTY(EditAnywhere, Category = "Record Archive")
	FText Title;

	/**
	 * 켜면 단계 줄마다 그 줄 첫 증강 이름을 작은 제목으로 ("별빛 분열 — 단계 강화").
	 * 끄면 구역 제목 뒤에 첫 줄 첫 증강 이름을 붙인다 ("스킬 1 · 스타 버스트")
	 */
	UPROPERTY(EditAnywhere, Category = "Record Archive")
	bool bTitleEachTree = false;
};

/** 기록 보관소 (UWHRecordArchiveViewModel). 칸 모양·배치는 WBP, 여기엔 데이터에 따라 바뀌는 값만 */
USTRUCT()
struct FWHRecordArchiveSettingsStruct
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Record Archive")
	TArray<FWHArchiveAugmentGroupStruct> AugmentGroups;

	/** 시드 탭 판 요약의 원소 이름 (Fire / Ice / Cosmic → "별마법"). 없으면 원소 키 그대로 */
	UPROPERTY(EditAnywhere, Category = "Record Archive")
	TMap<FName, FText> ElementNames;

	/** 몬스터 도감 표에 아이콘이 없을 때 쓰는 그림 */
	UPROPERTY(EditAnywhere, Category = "Record Archive")
	TSoftObjectPtr<UTexture2D> MonsterFallbackIcon;

	/** 잠긴 칸 그림 색 (검은 실루엣) */
	UPROPERTY(EditAnywhere, Category = "Record Archive")
	FLinearColor LockedIconColor = FLinearColor(0.f, 0.f, 0.f, 0.5f);

	/** 기본 글 색 (이름, 종류) */
	UPROPERTY(EditAnywhere, Category = "Record Archive")
	FLinearColor TextColor = FLinearColor(FColor(0xDA, 0xD3, 0xC5));

	/** 보조 글 (고르지 않은 탭·거르기 버튼, 설명) */
	UPROPERTY(EditAnywhere, Category = "Record Archive")
	FLinearColor TextSubColor = FLinearColor(FColor(0xB8, 0xB0, 0xA2));

	/** 흐린 글 (잠긴 이름, 빈 기록) */
	UPROPERTY(EditAnywhere, Category = "Record Archive")
	FLinearColor TextDimColor = FLinearColor(FColor(0x6E, 0x68, 0x5E));

	/** 금색 글 (도감 종류, 달성 날짜) */
	UPROPERTY(EditAnywhere, Category = "Record Archive")
	FLinearColor AccentColor = FLinearColor(FColor(0xA8, 0x90, 0x60));

	/** 보스 종류 글·테두리 */
	UPROPERTY(EditAnywhere, Category = "Record Archive")
	FLinearColor BossColor = FLinearColor(FColor(0xC9, 0x6A, 0x4A));

	/** 시드 탭 판 결과 글 색 (클리어 / 전멸 / 이탈) */
	UPROPERTY(EditAnywhere, Category = "Record Archive")
	FLinearColor ClearedColor = FLinearColor(FColor(0xE8, 0xCD, 0x8E));

	UPROPERTY(EditAnywhere, Category = "Record Archive")
	FLinearColor WipedColor = FLinearColor(FColor(0xC9, 0x6A, 0x4A));

	UPROPERTY(EditAnywhere, Category = "Record Archive")
	FLinearColor AbandonedColor = FLinearColor(FColor(0x9A, 0x95, 0x8B));

	/** 시드 탭 층 지도: 방 종류별 색. 없는 종류는 일반 방 색 */
	UPROPERTY(EditAnywhere, Category = "Record Archive")
	TMap<EWHRoomType, FLinearColor> RoomColors = {
		{ EWHRoomType::Start, FLinearColor(FColor(0x5F, 0x95, 0xDC)) },
		{ EWHRoomType::Normal, FLinearColor(FColor(0x8A, 0x7A, 0x5A)) },
		{ EWHRoomType::Boss, FLinearColor(FColor(0xC9, 0x6A, 0x4A)) },
		{ EWHRoomType::Bonfire, FLinearColor(FColor(0xA9, 0x7A, 0xE0)) },
		{ EWHRoomType::Gimmick, FLinearColor(FColor(0x8A, 0x7A, 0x5A)) },
		{ EWHRoomType::Rest, FLinearColor(FColor(0xE2, 0xAD, 0x4F)) } };

	/** 들어가지 않은 방의 불투명도 */
	UPROPERTY(EditAnywhere, Category = "Record Archive", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float UnvisitedRoomOpacity = 0.35f;

	/** 방 사이 통로 선 */
	UPROPERTY(EditAnywhere, Category = "Record Archive")
	FLinearColor ConnectionColor = FLinearColor(FColor(0x6E, 0x5E, 0x40));
};

/** 게임 중 ESC 메뉴 (UWHPauseMenuWidget). 기본값은 디자인 시스템 토큰 */
USTRUCT()
struct FWHPauseMenuSettingsStruct
{
	GENERATED_BODY()

	/** "일시 정지" (Font_WHUI_Title) */
	UPROPERTY(EditAnywhere, Category = "Font")
	FSlateFontInfo TitleFont;

	/** 층·지역 (Font_WHUI_NotoSerifKR Light 13) */
	UPROPERTY(EditAnywhere, Category = "Font")
	FSlateFontInfo LabelFont;

	/** 메뉴 버튼 (Font_WHUI_NotoSerifKR Light 16). 기본 버튼(계속하기)은 PrimaryButtonFont */
	UPROPERTY(EditAnywhere, Category = "Font")
	FSlateFontInfo ButtonFont;

	UPROPERTY(EditAnywhere, Category = "Font")
	FSlateFontInfo PrimaryButtonFont;

	/** 버튼 오른쪽 작은 안내 (ESC, 허브로) */
	UPROPERTY(EditAnywhere, Category = "Font")
	FSlateFontInfo ButtonHintFont;

	/** 뒤 화면 흐림 세기 (0 = 흐리지 않음) */
	UPROPERTY(EditAnywhere, Category = "Look", meta = (ClampMin = "0.0"))
	float BlurStrength = 6.0f;

	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor DimColor = FLinearColor(FColor(0x05, 0x04, 0x0A, 0x9E));

	/** 버튼 테두리·층 줄 (accent-dialog) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor AccentColor = FLinearColor(FColor(0xA8, 0x90, 0x60));

	/** 제목 아래 구분선 (gold-pale) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor GoldPaleColor = FLinearColor(FColor(0xE8, 0xCD, 0x8E));

	/** 버튼 바탕 (button-bg) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor ButtonColor = FLinearColor(FColor(0x14, 0x12, 0x10));

	/** "등반 포기" 버튼에 마우스를 올렸을 때 (hp) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor DangerColor = FLinearColor(FColor(0xD2, 0x34, 0x40));

	/** 제목 (text) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor TextColor = FLinearColor(FColor(0xEF, 0xE7, 0xD6));

	/** 보조 버튼 안내 (text-sub) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor TextSubColor = FLinearColor(FColor(0xA9, 0x9D, 0x86));

	/** 버튼 글자 (기본 / 보조: text-dialog / text-dialog-sub) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor ButtonTextColor = FLinearColor(FColor(0xDA, 0xD3, 0xC5));

	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor ButtonSubTextColor = FLinearColor(FColor(0xB8, 0xB0, 0xA2));

	/** 화면 가운데 메뉴 열 너비 */
	UPROPERTY(EditAnywhere, Category = "Layout")
	float MenuWidth = 440.0f;

	/** 버튼 안쪽 여백 (누르면 1px 내려감). 위·아래는 글꼴 줄 높이 여유를 빼서 글자 기준 왼쪽·위·아래 간격이 같게 */
	UPROPERTY(EditAnywhere, Category = "Layout")
	FMargin ButtonPadding = FMargin(16.0f, 15.0f, 16.0f, 15.0f);
};

/** U 캐릭터 정보 창 (UWHCharacterInfoWidget): 직업·능력치 + 이번 등반. 기본값은 디자인 시스템 토큰 */
USTRUCT()
struct FWHCharacterInfoSettingsStruct
{
	GENERATED_BODY()

	/** 창을 여닫는 입력 (U) */
	UPROPERTY(EditAnywhere, Category = "Input")
	TSoftObjectPtr<UInputAction> ToggleAction;

	/** 직업 이름, "이번 등반" (Font_WHUI_NotoSerifKR Medium 20) */
	UPROPERTY(EditAnywhere, Category = "Font")
	FSlateFontInfo TitleFont;

	/** 구역 라벨 (Font_WHUI_NotoSerifKR Light 13) */
	UPROPERTY(EditAnywhere, Category = "Font")
	FSlateFontInfo LabelFont;

	/** 능력치 이름, 증강 이름 (Font_WHUI_Body 15) */
	UPROPERTY(EditAnywhere, Category = "Font")
	FSlateFontInfo BodyFont;

	/** 수치 이름 (Font_WHUI_Body 12) */
	UPROPERTY(EditAnywhere, Category = "Font")
	FSlateFontInfo SmallFont;

	/** 능력치 값 (Font_WHUI_Number 16) */
	UPROPERTY(EditAnywhere, Category = "Font")
	FSlateFontInfo StatValueFont;

	/** 진행 시간·처치·피해 수치 (Font_WHUI_Number 22) */
	UPROPERTY(EditAnywhere, Category = "Font")
	FSlateFontInfo NumberFont;

	/** 구역 라벨 (accent-dialog) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor AccentColor = FLinearColor(FColor(0xA8, 0x90, 0x60));

	/** 창 금테·구분선 (gold) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor GoldColor = FLinearColor(FColor(0xC9, 0xA4, 0x5C));

	/** 창 바탕 (panel-top) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor PanelColor = FLinearColor(FColor(0x1A, 0x1A, 0x26, 0xE0));

	/** 본문 (text) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor TextColor = FLinearColor(FColor(0xEF, 0xE7, 0xD6));

	/** 수치 이름 (text-sub) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor TextSubColor = FLinearColor(FColor(0xA9, 0x9D, 0x86));

	/** 유물 칸 바탕 (slot-bottom) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor RelicSlotColor = FLinearColor(FColor(0x0C, 0x0B, 0x12));

	/** 유물 칸 테두리 (등급색). 없는 등급은 일반 색 */
	UPROPERTY(EditAnywhere, Category = "Look")
	TMap<EWHItemRarityType, FLinearColor> RarityColors = {
		{ EWHItemRarityType::Common, FLinearColor(FColor(0xC4, 0xC4, 0xC4)) },
		{ EWHItemRarityType::Uncommon, FLinearColor(FColor(0x7C, 0xE7, 0x89)) },
		{ EWHItemRarityType::Rare, FLinearColor(FColor(0x6C, 0xB3, 0xFF)) },
		{ EWHItemRarityType::Epic, FLinearColor(FColor(0xD3, 0x89, 0xF9)) },
		{ EWHItemRarityType::Legendary, FLinearColor(FColor(0xFF, 0xD3, 0x59)) } };

	/** 왼쪽(캐릭터)·오른쪽(이번 등반) 열 너비 */
	UPROPERTY(EditAnywhere, Category = "Layout")
	float ColumnWidth = 380.0f;

	/** 두 열 사이 */
	UPROPERTY(EditAnywhere, Category = "Layout")
	float ColumnGap = 48.0f;

	UPROPERTY(EditAnywhere, Category = "Layout")
	float JobIconSize = 32.0f;

	UPROPERTY(EditAnywhere, Category = "Layout")
	float RelicSlotSize = 56.0f;
};

/** 무한 도전 방의 도전/지나가기 선택 창 (UWHInfChallengeChoiceWidget). 기본값은 디자인 시스템 토큰 */
USTRUCT()
struct FWHInfChallengeChoiceSettingsStruct
{
	GENERATED_BODY()

	/** "무한 도전" (Font_WHUI_NotoSerifKR Medium 14) */
	UPROPERTY(EditAnywhere, Category = "Font")
	FSlateFontInfo TitleFont;

	/** 경고 문구 (Font_WHUI_NotoSerifKR Light 20) */
	UPROPERTY(EditAnywhere, Category = "Font")
	FSlateFontInfo BodyFont;

	/** 지나가기 버튼 (Font_WHUI_NotoSerifKR Light 17). 도전 버튼은 RiskButtonFont */
	UPROPERTY(EditAnywhere, Category = "Font")
	FSlateFontInfo ButtonFont;

	UPROPERTY(EditAnywhere, Category = "Font")
	FSlateFontInfo RiskButtonFont;

	/** "N초 뒤 그냥 지나감" (Font_WHUI_NotoSerifKR Light 13) */
	UPROPERTY(EditAnywhere, Category = "Font")
	FSlateFontInfo TimerFont;

	/** 창 바탕 (dialog-bg) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor PanelColor = FLinearColor(FColor(0x0A, 0x09, 0x08, 0xEB));

	/** 창 테두리·제목·버튼 테두리·시간 막대 (accent-dialog) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor AccentColor = FLinearColor(FColor(0xA8, 0x90, 0x60));

	/** 제목 아래 구분선, 고른 버튼 테두리 (gold-pale) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor GoldPaleColor = FLinearColor(FColor(0xE8, 0xCD, 0x8E));

	/** 버튼 바탕 (button-bg) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor ButtonColor = FLinearColor(FColor(0x14, 0x12, 0x10));

	/** 도전 버튼 테두리, 마감이 가까운 시간 막대 (hp) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor DangerColor = FLinearColor(FColor(0xD2, 0x34, 0x40));

	/** 경고 문구, 도전 버튼 글자 (text-dialog) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor TextColor = FLinearColor(FColor(0xDA, 0xD3, 0xC5));

	/** 지나가기 버튼 글자 (text-dialog-sub) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor ButtonSubTextColor = FLinearColor(FColor(0xB8, 0xB0, 0xA2));

	/** 남은 시간 글자 (text-sub) */
	UPROPERTY(EditAnywhere, Category = "Look")
	FLinearColor TextSubColor = FLinearColor(FColor(0xA9, 0x9D, 0x86));

	/** 고르지 않은 버튼 불투명도 */
	UPROPERTY(EditAnywhere, Category = "Look", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float UnpickedOpacity = 0.45f;

	/** 남은 시간이 이 초 이하면 막대를 DangerColor로 */
	UPROPERTY(EditAnywhere, Category = "Look", meta = (ClampMin = "0.0"))
	float WarningSeconds = 5.0f;

	UPROPERTY(EditAnywhere, Category = "Layout")
	float PanelWidth = 560.0f;

	UPROPERTY(EditAnywhere, Category = "Layout")
	FMargin PanelPadding = FMargin(36.0f, 32.0f, 36.0f, 28.0f);

	UPROPERTY(EditAnywhere, Category = "Layout")
	FMargin ButtonPadding = FMargin(24.0f, 15.0f, 24.0f, 15.0f);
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

	/** 메인 화면 (Modal 레이어, MainMenu 뷰모델). 프론트엔드 단계가 MainMenu일 때 L_MainMenu의 기본 화면 */
	UPROPERTY(Config, EditAnywhere, Category = "Widgets")
	TSoftClassPtr<UUserWidget> MainMenuWidgetClass;

	/** 설정 화면 (Modal 레이어, Settings 뷰모델). 메인 화면·인게임 어디서든 Settings 뷰모델 Open으로 연다 */
	UPROPERTY(Config, EditAnywhere, Category = "Widgets")
	TSoftClassPtr<UUserWidget> SettingsWidgetClass;

	/** 직업 선택 화면 (Modal 레이어, CharacterSelect 뷰모델). 프론트엔드 단계가 CharacterSelect일 때 L_MainMenu에 뜬다 */
	UPROPERTY(Config, EditAnywhere, Category = "Widgets")
	TSoftClassPtr<UUserWidget> CharacterSelectWidgetClass;

	/** 기록 보관소 (Modal 레이어, RecordArchive 뷰모델). 메인 화면·ESC 메뉴의 "기록 보관소"가 연다 */
	UPROPERTY(Config, EditAnywhere, Category = "Widgets")
	TSoftClassPtr<UUserWidget> RecordArchiveWidgetClass;

	UPROPERTY(Config, EditAnywhere, Category = "Record Archive")
	FWHRecordArchiveSettingsStruct RecordArchive;

	/** 직업 확정 뒤 처음 한 번 보는 튜토리얼 영상. 비워 두면 영상 단계를 건너뛴다 */
	UPROPERTY(Config, EditAnywhere, Category = "Frontend")
	TSoftObjectPtr<UMediaSource> IntroVideo;

	/** 직업 선택 카드 3D 미리보기 액터를 스폰할 곳 (L_MainMenu에서 카메라에 안 보이는 곳) */
	UPROPERTY(Config, EditAnywhere, Category = "Character Select")
	FVector HeroPreviewSpawnLocation = FVector(0.0, 0.0, -10000.0);

	/** 직업 카드에 마우스를 올리거나 포커스가 오면 위로 뜨는 거리 */
	UPROPERTY(Config, EditAnywhere, Category = "Character Select")
	float HeroCardHoverLift = 6.0f;

	/** 메인 메뉴 줄 (위에서부터) */
	UPROPERTY(Config, EditAnywhere, Category = "Main Menu")
	TArray<FWHMainMenuItemSettingsStruct> MainMenuItems;

	/** 오른쪽 아래 버전 글. {0} = 프로젝트 설정의 버전 */
	UPROPERTY(Config, EditAnywhere, Category = "Main Menu")
	FText VersionFormat;

	/** 비활성 메뉴 줄·적용 버튼의 불투명도 */
	UPROPERTY(Config, EditAnywhere, Category = "Main Menu", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DisabledOpacity = 0.45f;

	UPROPERTY(Config, EditAnywhere, Category = "Settings Screen")
	FWHSettingsScreenSettingsStruct SettingsScreen;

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

	/** 등반 확인창·공용 확인창(UWHConfirmPromptWidget) 글꼴 (Light / Medium 타입페이스). 비워 두면 엔진 기본 글꼴 */
	UPROPERTY(Config, EditAnywhere, Category = "Party Board")
	TSoftObjectPtr<UFont> RunStartPromptFont;

	/** 스킬 슬롯에 조작 키를 표시할 때 찾는 입력 액션 (키 변경을 따라감) */
	UPROPERTY(Config, EditAnywhere, Category = "Input")
	TSoftObjectPtr<UInputAction> Skill1InputAction;

	UPROPERTY(Config, EditAnywhere, Category = "Input")
	TSoftObjectPtr<UInputAction> Skill2InputAction;

	/** 층 이동 로딩화면 위젯 (WHFloorLoadingWidget 상속) */
	UPROPERTY(Config, EditAnywhere, Category = "Loading")
	TSoftClassPtr<UWHFloorLoadingWidget> FloorLoadingWidgetClass;

	/** 맵 이동 로딩화면에 띄울 카드 글씨 (튜토리얼, 허브 ...). 목록에 없는 맵은 로딩 표시만. 런 시작은 1층 카드 */
	UPROPERTY(Config, EditAnywhere, Category = "Loading")
	TMap<TSoftObjectPtr<UWorld>, FWHLevelLoadingCardStruct> LevelLoadingCards;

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

	UPROPERTY(Config, EditAnywhere, Category = "Floor Map")
	FWHFloorMapSettingsStruct FloorMap;

	UPROPERTY(Config, EditAnywhere, Category = "Tutorial")
	FWHTutorialSettingsStruct Tutorial;

	/** 게임 중 ESC 메뉴 */
	UPROPERTY(Config, EditAnywhere, Category = "Pause Menu")
	FWHPauseMenuSettingsStruct PauseMenu;

	/** U 캐릭터 정보 창 */
	UPROPERTY(Config, EditAnywhere, Category = "Character Info")
	FWHCharacterInfoSettingsStruct CharacterInfo;

	/** 무한 도전 선택 창 */
	UPROPERTY(Config, EditAnywhere, Category = "Inf Challenge")
	FWHInfChallengeChoiceSettingsStruct InfChallengeChoice;

	/** C++로 만드는 UI 버튼을 누를 때 소리 (WBP 버튼은 각자 버튼 스타일의 Pressed Sound) */
	UPROPERTY(Config, EditAnywhere, Category = "Sound")
	TSoftObjectPtr<USoundBase> ButtonClickSound;

	/** 직업 확정(로딩 후 진짜 게임 시작) 확인 버튼을 누를 때 소리. 이 버튼은 클릭 소리 대신 이 소리만 난다 */
	UPROPERTY(Config, EditAnywhere, Category = "Sound")
	TSoftObjectPtr<USoundBase> GameStartConfirmSound;

	/** 유물 보관함을 열 때 소리 */
	UPROPERTY(Config, EditAnywhere, Category = "Sound")
	TSoftObjectPtr<USoundBase> RelicStorageOpenSound;

	/** 층 지도를 열 때 소리 */
	UPROPERTY(Config, EditAnywhere, Category = "Sound")
	TSoftObjectPtr<USoundBase> FloorMapOpenSound;
};
