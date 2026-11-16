#pragma once

#include "CoreMinimal.h"
#include "Components/Button.h"
#include "WHMenuItemButton.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWHOnMenuItemFocusedDelegate);

/**
 * 메인 메뉴 한 줄의 버튼. "선택 = 마우스를 올린 줄 또는 키보드 포커스가 있는 줄"을 포커스 하나로 맞춘다.
 *  - 마우스를 올리면 키보드 포커스를 가져간다 (그래서 ↑↓는 마지막으로 올린 줄에서 이어진다).
 *  - 포커스를 받으면 OnFocused (MVVM 뷰 이벤트로 뷰모델 Select).
 *  - 뷰모델 선택 표시를 SetFocusWhenSelected에 바인딩하면, 처음 열릴 때 선택된 줄이 포커스를 가져간다.
 * 순수 WBP는 버튼 포커스를 받을 길이 없어서 만든 버튼 위젯이다 (UWHToggleButton과 같은 처지).
 */
UCLASS()
class PROJECTWH_API UWHMenuItemButton : public UButton
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void SetFocusWhenSelected(bool bInSelected);

	UPROPERTY(BlueprintAssignable, Category = "WH|UI")
	FWHOnMenuItemFocusedDelegate OnFocused;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	UFUNCTION()
	void HandleHovered();

	void HandleReceivedFocus();

	/** 위젯이 아직 화면 트리에 없으면(만들어지는 중) 다음 프레임에 다시 */
	void TryTakeFocus();

	bool bWantsFocus = false;
	int32 FocusRetries = 0;
};
