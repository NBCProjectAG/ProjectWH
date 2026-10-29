#pragma once

#include "CoreMinimal.h"
#include "WHViewModelBase.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Components/SlateWrapperTypes.h"
#include "WHInteractionViewModel.generated.h"

struct FWHInteractionFocusMessageStruct;

/** 상호작용 안내 ("[F] 화톳불"). 내 캐릭터의 상호작용 컴포넌트가 로컬에서 발행하는 FocusChanged를 받는다. (전역 이름 "Interaction") */
UCLASS()
class PROJECTWH_API UWHInteractionViewModel : public UWHViewModelBase
{
	GENERATED_BODY()

public:
	virtual void Bind(APlayerController* InController) override;
	virtual void Unbind() override;

	/** 메뉴/모달 화면이 위에 떠 있는 동안 안내를 숨긴다 (UI 매니저가 부른다) */
	void SetSuppressed(bool bInSuppressed);

protected:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility PromptVisibility = ESlateVisibility::Collapsed;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText PromptText;

private:
	void HandleFocusChanged(FGameplayTag Channel, const FWHInteractionFocusMessageStruct& Message);
	void RefreshVisibility();

	bool bHasTarget = false;
	bool bSuppressed = false;

	FGameplayMessageListenerHandle FocusListener;
};
