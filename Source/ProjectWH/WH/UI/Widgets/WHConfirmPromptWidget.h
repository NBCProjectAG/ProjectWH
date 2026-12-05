#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHConfirmPromptWidget.generated.h"

class UButton;
class USoundBase;
class UTextBlock;

/** 확인창 한 번의 내용 */
struct FWHConfirmPromptArgs
{
	/** 본문 위 작은 금색 글 (직업 이름 등). 비우면 안 보인다 */
	FText Title;

	/** AutoCancelSeconds > 0 이면 {0} 자리에 남은 초가 들어간다 */
	FText Message;

	/** 본문 아래 작은 설명. 비우면 안 보인다 */
	FText Detail;

	FText ConfirmLabel;
	FText CancelLabel;
	TFunction<void()> OnConfirm;
	TFunction<void()> OnCancel;

	/** 0보다 크면 이 시간이 지나면 취소로 닫힌다 (해상도 되돌림) */
	float AutoCancelSeconds = 0.0f;

	/** 확인 버튼을 누를 때 클릭 소리 대신 낼 소리. 비우면 클릭 소리 */
	TSoftObjectPtr<USoundBase> ConfirmSound;
};

/**
 * 공용 확인창 (게임 종료, 바꾼 설정 버리기, 해상도 유지). 등반 확인창과 같은 C++ 팝업 모양.
 * UI 매니저 ShowConfirmPrompt가 Modal 레이어로 띄운다. 처음 포커스는 확인 버튼, ESC는 취소.
 */
UCLASS()
class PROJECTWH_API UWHConfirmPromptWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(FWHConfirmPromptArgs&& InArgs);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnFocusReceived(const FGeometry& InGeometry, const FFocusEvent& InFocusEvent) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	void BuildLayout();
	UButton* MakeButton(TObjectPtr<UTextBlock>& OutLabel, bool bPrimary);
	void RefreshMessage();
	void Finish(bool bConfirmed);

	UFUNCTION()
	void HandleConfirmClicked();

	UFUNCTION()
	void HandleCancelClicked();

	FWHConfirmPromptArgs Args;
	double AutoCancelAt = 0.0;
	FTimerHandle CountdownTimer;
	bool bFinished = false;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> MessageText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DetailText;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ConfirmButton;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ConfirmLabel;

	UPROPERTY(Transient)
	TObjectPtr<UButton> CancelButton;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CancelLabel;
};
