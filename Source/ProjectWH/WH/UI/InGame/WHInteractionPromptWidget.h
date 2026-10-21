#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "WHInteractionPromptWidget.generated.h"

class UCanvasPanel;
struct FWHInteractionFocusMessageStruct;

/**
 * 상호작용 안내("[F] 루팅")를 대상(몬스터 시체, 화톳불 등) 위 월드 위치에 띄운다.
 * 안내 모양·문구는 WH UI 설정 → Interaction Prompt의 WBP가 Interaction 뷰모델에 바인딩해서 그리고,
 * 이 위젯은 Message.Interaction.FocusChanged로 대상만 받아 그 WBP를 대상 머리 위로 옮긴다.
 * UI 매니저가 HUD와 같이 띄운다.
 */
UCLASS()
class PROJECTWH_API UWHInteractionPromptWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	void HandleFocusChanged(FGameplayTag Channel, const FWHInteractionFocusMessageStruct& Message);

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> Canvas;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> Prompt;

	TWeakObjectPtr<AActor> Target;

	FGameplayMessageListenerHandle FocusListener;
};
