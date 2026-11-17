#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "WH/Tutorial/WHTutorialTypes.h"
#include "WHTutorialObjectiveWidget.generated.h"

class UImage;
class URichTextBlock;
class UTextBlock;
class UWidgetAnimation;

/**
 * 튜토리얼 목표 안내 (왼쪽 위 패널). WBP_WHTutorialObjective의 부모.
 * Message.Tutorial.ProgressChanged를 받아 단계가 바뀌면 AnimOut → 내용 교체 → AnimIn,
 * 횟수가 오르면 AnimCountPop, 달성하면 체크를 켜고 AnimComplete. 움직임은 전부 WBP 애니메이션.
 * 튜토리얼 진행을 받기 전엔 Collapsed.
 */
UCLASS(Abstract)
class PROJECTWH_API UWHTutorialObjectiveWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> StageText;

	/** <Hl>, <Key> 리치 텍스트 */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<URichTextBlock> DescriptionText;

	/** 횟수 줄 전체 (CountText + RequiredText) */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UWidget> CountBox;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> CountText;

	/** "/ 3" */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> RequiredText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> CheckImage;

	UPROPERTY(Transient, meta = (BindWidgetAnim))
	TObjectPtr<UWidgetAnimation> AnimIn;

	UPROPERTY(Transient, meta = (BindWidgetAnim))
	TObjectPtr<UWidgetAnimation> AnimOut;

	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> AnimCountPop;

	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> AnimComplete;

private:
	void HandleProgress(FGameplayTag Channel, const FWHTutorialProgressStruct& Progress);
	void ShowStep(const FWHTutorialProgressStruct& Progress);
	void ApplyCount(const FWHTutorialProgressStruct& Progress);

	UFUNCTION()
	void HandleAnimOutFinished();

	FWHTutorialProgressStruct Current;
	FWHTutorialProgressStruct Pending;
	bool bSwapping = false;

	FGameplayMessageListenerHandle Listener;
};
