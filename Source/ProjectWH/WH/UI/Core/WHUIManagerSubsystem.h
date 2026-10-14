#pragma once

#include "CoreMinimal.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "WHUIManagerSubsystem.generated.h"

class UUserWidget;
class UWHAugmentSelectViewModel;
class UWHEnemyBarsWidget;
class UWHViewModelBase;
struct FWHLoadingMessageStruct;

/** 화면 레이어. 레이어가 Z 순서와 입력 모드를 정한다. */
UENUM(BlueprintType)
enum class EWHUILayerType : uint8
{
	Game,	// 상시 HUD. 게임 입력, 커서 숨김
	Menu,	// 증강 선택, 파티 보드. 게임+UI 입력, 커서 표시
	Modal	// ESC 메뉴, 런 결과. UI 입력만, 커서 표시
};

USTRUCT()
struct FWHUIStackEntryStruct
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UUserWidget> Widget;

	EWHUILayerType Layer = EWHUILayerType::Menu;
};

/**
 * 로컬 플레이어마다 하나. 모든 UI를 여기서 띄우고 닫는다.
 * - 레이어별 Z 순서 (Game 0 / Menu 10 / Modal 100)
 * - Menu·Modal 위젯을 열린 순서대로 쌓고, 맨 위 위젯의 레이어로 입력 모드를 정한다.
 *   하나가 닫히면 남은 맨 위 위젯 기준으로 되돌리고, 다 닫히면 게임 입력으로 돌아간다.
 * - HUD는 로딩화면이 내려간 뒤에 만들고, 로딩이 시작되면 전부 치운다.
 * - 뷰모델을 만들어 MVVM 전역 컬렉션에 이름으로 등록한다. WBP는 그 이름으로 찾는다.
 *   (PlayerStatus, SkillBar, Party, RunInfo, Boss, Interaction, AugmentSelect, Toast)
 */
UCLASS()
class PROJECTWH_API UWHUIManagerSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** 로딩화면이 내려가면 HUD를 띄운다 (AWHPlayerController::BeginPlay에서 호출) */
	void ShowHUDAfterLoading();

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	UUserWidget* PushWidget(EWHUILayerType Layer, TSubclassOf<UUserWidget> WidgetClass);

	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void PopWidget(UUserWidget* Widget);

	/** HUD 포함 매니저가 띄운 위젯을 모두 닫고 게임 입력으로 되돌린다 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void ClearAll();

private:
	UFUNCTION()
	void HandleLoadingScreenHidden();

	void HandleLoadingStarted(FGameplayTag Channel, const FWHLoadingMessageStruct& Message);
	void HandleAugmentSelectVisibilityChanged(bool bVisible);
	void ApplyInputMode();

	void CreateViewModels();
	void BindViewModels(APlayerController* PC);
	void UnbindViewModels();

	APlayerController* GetPlayerController() const;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> HUDWidget;

	/** 적 머리 위 체력바 (HUD와 같이 뜨고 같이 치운다) */
	UPROPERTY(Transient)
	TObjectPtr<UWHEnemyBarsWidget> EnemyBarsWidget;

	/** 열린 Menu·Modal 위젯 (뒤가 맨 위) */
	UPROPERTY(Transient)
	TArray<FWHUIStackEntryStruct> WidgetStack;

	FGameplayMessageListenerHandle LoadingStartedListener;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UWHViewModelBase>> ViewModels;

	UPROPERTY(Transient)
	TObjectPtr<UWHAugmentSelectViewModel> AugmentSelectViewModel;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> AugmentSelectWidget;

	/** 뷰모델이 지금 연결된 컨트롤러 */
	TWeakObjectPtr<APlayerController> BoundController;
	bool bViewModelsBound = false;
};
