#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHRunStartPromptWidget.generated.h"

class UButton;
class UTextBlock;

/**
 * 허브 비석의 솔로 등반 확인창 (솔로 출시용 임시, UWHUISettings::bSoloOnly).
 *  - 멈춘 솔로 런이 있으면: "N층 화톳불에서 멈춘 등반이 있습니다." [포기] [이어 하기]. 포기하면 아래 창으로.
 *  - 없으면: "등반을 시작하시겠습니까?" [취소] [등반]. 등반은 로비 없이 바로 솔로 런 (UWHSessionSubsystem::StartSoloRun).
 * WBP 없이 C++에서 위젯을 짠다. 정식 디자인이 나오면 같은 동작의 WBP로 바꾼다. UI 매니저가 Modal 레이어로 띄운다.
 */
UCLASS()
class PROJECTWH_API UWHRunStartPromptWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;

private:
	enum class EMode : uint8 { Resume, Start };

	void BuildLayout();
	UButton* MakeButton(TObjectPtr<UTextBlock>& OutLabel, bool bPrimary);

	/** 멈춘 런 저장이 있으면 Resume, 없으면 Start로 문구와 버튼을 맞춘다 */
	void RefreshMode();
	void ClosePrompt();

	UFUNCTION()
	void HandlePrimaryClicked();

	UFUNCTION()
	void HandleSecondaryClicked();

	EMode Mode = EMode::Start;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> MessageText;

	UPROPERTY(Transient)
	TObjectPtr<UButton> PrimaryButton;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PrimaryLabel;

	UPROPERTY(Transient)
	TObjectPtr<UButton> SecondaryButton;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SecondaryLabel;
};
