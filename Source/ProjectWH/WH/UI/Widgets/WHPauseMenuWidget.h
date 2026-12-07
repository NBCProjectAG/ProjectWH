#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHPauseMenuWidget.generated.h"

class UButton;
class UTextBlock;
class UVerticalBox;
struct FWHPauseMenuSettingsStruct;

/**
 * 게임 중 ESC 메뉴. UI 매니저가 Modal 레이어로 띄우고(OpenPauseMenu), 떠 있는 동안 게임을 멈춘다.
 * 화면 가운데 한 열: 계속하기 / 설정 / 저장하고 나가기 / 등반 포기 / 메인으로 / 게임 종료.
 * 런 밖(허브·튜토리얼)에선 층 줄과 등반 버튼을 숨긴다. 이번 등반 정보는 U 캐릭터 정보 창(UWHCharacterInfoWidget).
 * 확인창(UWHConfirmPromptWidget)과 같은 C++ 팝업. 글꼴·색·크기는 WH UI 설정 Pause Menu.
 */
UCLASS()
class PROJECTWH_API UWHPauseMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 층 이동 때 받은 지역 이름 (머리 줄 "3층 · 지역") */
	void Setup(const FText& InRegionName);

	/** 계속하기, ESC */
	void Resume();

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnFocusReceived(const FGeometry& InGeometry, const FFocusEvent& InFocusEvent) override;

private:
	void BuildLayout();
	UButton* AddMenuButton(UVerticalBox* Column, const FText& Label, const FText& Hint, bool bPrimary, bool bDanger);
	UTextBlock* MakeText(const FSlateFontInfo& Font, const FLinearColor& Color);
	void RefreshRun();
	void SetPaused(bool bPaused);

	UFUNCTION()
	void HandleResumeClicked();

	UFUNCTION()
	void HandleSettingsClicked();

	UFUNCTION()
	void HandleRecordArchiveClicked();

	UFUNCTION()
	void HandleSuspendClicked();

	UFUNCTION()
	void HandleAbandonClicked();

	UFUNCTION()
	void HandleMainMenuClicked();

	UFUNCTION()
	void HandleQuitClicked();

	const FWHPauseMenuSettingsStruct& GetSettings() const;

	FText RegionName;
	bool bInRun = false;
	bool bPausedByMenu = false;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ResumeButton;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> LocationText;

	/** 등반 중에만 보이는 버튼 (저장하고 나가기, 등반 포기) */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UWidget>> RunOnlyWidgets;
};
