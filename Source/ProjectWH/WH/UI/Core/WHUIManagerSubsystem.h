#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "WHUIManagerSubsystem.generated.h"

class IInputProcessor;
class SWidget;
class UUserWidget;
class UWHAugmentSelectViewModel;
class UWHCharacterSelectViewModel;
class UWHScreenViewModelBase;
class UWHSettingsViewModel;
class UWHRecordArchiveViewModel;
class UWHViewModelBase;
struct FWHConfirmPromptArgs;
struct FWHFrontendPhaseChangedStruct;
struct FWHLoadingMessageStruct;

/** 화면 레이어. 레이어가 Z 순서와 입력 모드를 정한다. */
UENUM(BlueprintType)
enum class EWHUILayerType : uint8
{
	Game,	// 상시 HUD. 게임 입력, 커서 숨김
	Menu,	// 증강 선택, 파티 보드. 게임+UI 입력, 커서 표시
	Modal	// ESC 메뉴, 런 결과, 대기실. UI 입력만, 커서 표시
};

/** 레벨마다 로딩화면이 내려간 뒤 처음 띄우는 화면 */
UENUM()
enum class EWHUIBaseScreenType : uint8
{
	InGame,		// HUD + 월드 표시 (Tutorial, Hub, 런)
	Lobby,		// 대기실 (L_Lobby)
	Frontend	// 프론트엔드 단계별 화면 (L_MainMenu: MainMenu 단계 → 메인 화면)
};

USTRUCT()
struct FWHUIStackEntryStruct
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UUserWidget> Widget;

	EWHUILayerType Layer = EWHUILayerType::Menu;

	/** 떠 있는 동안 캐릭터 조작을 막는다 (Menu 레이어여도 UI 전용 입력) */
	bool bBlockGameInput = false;

	/** 뷰모델이 여닫는 화면이면 그 뷰모델 (ESC로 닫을 때 씀) */
	UPROPERTY()
	TObjectPtr<UWHScreenViewModelBase> ScreenViewModel;

	/** 위에 다른 창이 덮일 때 이 창에서 포커스를 갖고 있던 위젯. 다시 맨 위가 되면 여기로 돌려준다 */
	TWeakPtr<SWidget> LastFocusedWidget;
};

/** 뷰모델의 bVisible로 여닫는 화면 하나 */
USTRUCT()
struct FWHUIScreenStruct
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UWHScreenViewModelBase> ViewModel;

	TSoftClassPtr<UUserWidget> WidgetClass;

	EWHUILayerType Layer = EWHUILayerType::Menu;

	/** 열려 있으면 그 위젯 */
	UPROPERTY()
	TObjectPtr<UUserWidget> Widget;
};

/**
 * 로컬 플레이어마다 하나. 모든 UI를 여기서 띄우고 닫는다.
 * - 레이어별 Z 순서 (Game 0 / Menu 10 / Modal 100)
 * - Menu·Modal 위젯을 열린 순서대로 쌓고, 맨 위 위젯의 레이어로 입력 모드를 정한다.
 *   하나가 닫히면 남은 맨 위 위젯 기준으로 되돌리고, 다 닫히면 게임 입력으로 돌아간다.
 * - 레벨의 기본 화면(HUD 또는 대기실)은 로딩화면이 내려간 뒤에 만들고, 로딩이 시작되면 전부 치운다.
 * - 뷰모델을 만들어 MVVM 전역 컬렉션에 이름으로 등록한다. WBP는 그 이름으로 찾는다.
 *   (PlayerStatus, SkillBar, Party, RunInfo, Boss, Interaction, AugmentSelect, Toast, RunResult, PartyBoard, Lobby, MainMenu, Settings)
 * - 화면 뷰모델(UWHScreenViewModelBase)의 bVisible이 바뀌면 그 화면 위젯을 Push/Pop 한다.
 * - ESC: 맨 위 화면이 포커스를 갖고 있고 ESC로 닫을 수 있으면 그 뷰모델의 Close를 부른다.
 */
UCLASS()
class PROJECTWH_API UWHUIManagerSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** 로딩화면이 내려가면 이 레벨의 기본 화면을 띄운다 (각 PlayerController의 BeginPlay에서 호출) */
	void ShowBaseScreenAfterLoading(EWHUIBaseScreenType InBaseScreen);

	/** ESC. 맨 위 화면을 닫았거나, 아무 창도 없는 게임 화면이라 ESC 메뉴를 열었으면 true (입력을 먹는다) */
	bool HandleBackKey();

	/** 설정 화면 뷰모델 (ESC 메뉴의 설정이 연다) */
	UWHSettingsViewModel* GetSettingsViewModel() const;

	/** 기록 보관소 뷰모델 (ESC 메뉴의 기록 보관소가 연다) */
	UWHRecordArchiveViewModel* GetRecordArchiveViewModel() const;

	/** 설정 화면이 키 입력을 기다리는 중이면 그 키를 넘긴다. 먹었으면 true */
	bool HandleCapturedKey(const FKey& Key);

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	UUserWidget* PushWidget(EWHUILayerType Layer, TSubclassOf<UUserWidget> WidgetClass, bool bBlockGameInput = false);

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void PopWidget(UUserWidget* Widget);

	/** 같은 레이어 화면들 중 맨 위로 올리고 포커스를 준다 (같이 떠 있는 I·U 창을 누를 때) */
	void BringToFront(UUserWidget* Widget);

	/** 층 이동 로딩화면을 덮는다 (서버가 층 생성을 시작할 때, AWHPlayerController가 부른다). 표시 중에는 게임 입력을 막는다 */
	void ShowFloorLoading(int32 Floor, const FText& RegionName, const FText& Lore);

	/** 층 생성이 끝났다 — 등장 연출이 끝나는 대로 퇴장하고 화면을 치운다 */
	void HideFloorLoading();

	/** 층 이동 로딩화면이 떠 있는가 (퇴장 연출 중 포함) */
	bool IsFloorLoadingShown() const { return FloorLoadingWidget != nullptr; }

	/** 솔로 등반 확인창 (이어 하기/포기 또는 등반/취소). 솔로 출시용으로 파티 보드 대신 뜬다 (UWHUISettings::bSoloOnly) */
	void ShowRunStartPrompt();

	/** 공용 확인창 (Modal). 버튼을 누르면 스스로 닫고 콜백을 부른다 */
	void ShowConfirmPrompt(FWHConfirmPromptArgs&& Args);

	/** HUD 포함 매니저가 띄운 위젯을 모두 닫고 게임 입력으로 되돌린다 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void ClearAll();

private:
	UFUNCTION()
	void HandleLoadingScreenHidden();

	void HandleLoadingStarted(FGameplayTag Channel, const FWHLoadingMessageStruct& Message);
	void HandleFrontendPhaseChanged(FGameplayTag Channel, const FWHFrontendPhaseChangedStruct& Message);

	UFUNCTION()
	void HandleFloorLoadingOutroFinished();

	/** 층 로딩화면이 떴다/걷히기 시작했다 → BGM 줄이기/되돌리기 */
	void SetMusicFloorLoadingShown(bool bShown) const;
	void HandleAugmentSelectVisibilityChanged(bool bVisible);
	void HandleScreenVisibilityChanged(bool bVisible, UWHScreenViewModelBase* ViewModel);

	/** 아무 창도 없는 게임 화면에서 ESC → ESC 메뉴. 열 수 없는 때(로딩·컷신)면 false */
	bool TryOpenPauseMenu();

	/** 쌓인 Menu·Modal 창을 위에서부터 모두 닫는다 (HUD 등 Game 레이어는 그대로). 런 결과 화면 직전 */
	void CloseAllWindows();
	void ApplyInputMode();

	void ShowInGameScreen(APlayerController* PC);
	void ShowLobbyScreen(APlayerController* PC);

	/** 프론트엔드 단계에 맞는 화면 (MainMenu → 메인 화면, CharacterSelect → 직업 선택. 그 외 단계 화면은 아직 없음) */
	void ShowFrontendScreen();

	void CreateViewModels();
	void AddScreen(UWHScreenViewModelBase* ViewModel, const TSoftClassPtr<UUserWidget>& WidgetClass, EWHUILayerType Layer);
	void BindViewModels(APlayerController* PC);
	void UnbindViewModels();

	APlayerController* GetPlayerController() const;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> HUDWidget;

	UPROPERTY(Transient)
	TObjectPtr<class UWHFloorLoadingWidget> FloorLoadingWidget;

	/** 층 로딩화면 클래스. 첫 층 이동 때 동기 로드로 끊기지 않게 시작할 때 비동기로 올려 쥐고 있는다 (폰트 포함) */
	UPROPERTY(Transient)
	TSubclassOf<class UWHFloorLoadingWidget> FloorLoadingWidgetClass;

	/** 떠 있는 ESC 메뉴 (닫히면 스스로 PopWidget) */
	UPROPERTY(Transient)
	TWeakObjectPtr<class UWHPauseMenuWidget> PauseMenuWidget;

	/** 마지막으로 받은 층의 지역 이름 (ESC 메뉴 머리 줄). 첫 층은 레벨 로딩화면이 덮어 층 로딩화면은 안 떠도 이름은 받는다 */
	FText CurrentRegionName;

	/** 떠 있는 솔로 등반 확인창 (닫히면 스스로 PopWidget) */
	UPROPERTY(Transient)
	TWeakObjectPtr<UUserWidget> RunStartPrompt;

	/** 적 머리 위 체력바, 전투 숫자, 상호작용 안내 (HUD와 같이 뜨고 같이 치운다) */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UUserWidget>> WorldWidgets;

	/** 열린 Menu·Modal 위젯 (뒤가 맨 위) */
	UPROPERTY(Transient)
	TArray<FWHUIStackEntryStruct> WidgetStack;

	FGameplayMessageListenerHandle LoadingStartedListener;
	FGameplayMessageListenerHandle FrontendPhaseListener;

	/** 메인 화면 (프론트엔드 기본 화면, 스택에 Modal로 들어간다) */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> MainMenuWidget;

	/** 설정 화면 (키 입력 대기를 입력 전처리기가 넘긴다) */
	UPROPERTY(Transient)
	TObjectPtr<UWHSettingsViewModel> SettingsViewModel;

	/** 기록 보관소 (메인 화면, ESC 메뉴) */
	UPROPERTY(Transient)
	TObjectPtr<UWHRecordArchiveViewModel> RecordArchiveViewModel;

	/** 직업 선택 화면 (프론트엔드 단계가 CharacterSelect일 때 연다) */
	UPROPERTY(Transient)
	TObjectPtr<UWHCharacterSelectViewModel> CharacterSelectViewModel;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UWHViewModelBase>> ViewModels;

	UPROPERTY(Transient)
	TObjectPtr<UWHAugmentSelectViewModel> AugmentSelectViewModel;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> AugmentSelectWidget;

	/** 뷰모델이 여닫는 화면들 (런 결과, 파티 보드) */
	UPROPERTY(Transient)
	TArray<FWHUIScreenStruct> Screens;

	/** 대기실 (로비의 기본 화면, 스택에 Modal로 들어간다) */
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> LobbyWidget;

	EWHUIBaseScreenType BaseScreen = EWHUIBaseScreenType::InGame;

	/** ESC를 다른 입력보다 먼저 받는다 */
	TSharedPtr<IInputProcessor> BackInputProcessor;

	/** 뷰모델이 지금 연결된 컨트롤러 */
	TWeakObjectPtr<APlayerController> BoundController;
	bool bViewModelsBound = false;
};
