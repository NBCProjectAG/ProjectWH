#pragma once

#include "CoreMinimal.h"
#include "Components/Button.h"
#include "WHToggleButton.generated.h"

/**
 * 눌린 모양을 유지할 수 있는 버튼 (대기실 "준비 완료" 등).
 * bPressedLook이 켜져 있으면 버튼 스타일의 Pressed 그림·여백을 평상시·호버 때도 쓴다.
 * 그림은 버튼 자기 스타일에서만 가져오므로 따로 겹친 이미지가 없고, MVVM에서 뷰모델 값을 바로 바인딩한다.
 */
UCLASS()
class PROJECTWH_API UWHToggleButton : public UButton
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintSetter)
	void SetPressedLook(bool bInPressedLook);

	bool GetPressedLook() const { return bPressedLook; }

protected:
	virtual void SynchronizeProperties() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter = SetPressedLook, Category = "WH|UI")
	bool bPressedLook = false;

	/** 눌린 모양일 때 내용(글자 등) 색. 평소엔 버튼의 ColorAndOpacity */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WH|UI")
	FLinearColor PressedLookContentColor = FLinearColor::White;

private:
	void ApplyPressedLook();

	/** SButton이 스타일을 포인터로 들고 있으므로 눌린 모양 스타일은 여기 보관한다 */
	FButtonStyle PressedLookStyle;
};
