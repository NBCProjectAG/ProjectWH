#pragma once

#include "CoreMinimal.h"
#include "WHViewModelBase.h"
#include "WHScreenViewModelBase.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FWHOnScreenVisibilityChanged, bool /*bVisible*/);

/**
 * 열고 닫히는 화면 하나(런 결과, 파티 보드)의 뷰모델 부모.
 * 뷰모델은 bVisible만 바꾸고, UI 매니저가 OnVisibilityChanged를 받아 위젯을 Push/Pop 한다.
 * ESC(뒤로)는 매니저가 맨 위 화면의 CanCloseWithBack을 보고 Close를 부른다.
 */
UCLASS(Abstract)
class PROJECTWH_API UWHScreenViewModelBase : public UWHViewModelBase
{
	GENERATED_BODY()

public:
	virtual void Unbind() override;

	/** 닫기 버튼, ESC. 하위 클래스는 정리한 뒤 Super를 부른다 */
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	virtual void Close();

	/** ESC로 닫을 수 있는 화면인지 */
	virtual bool CanCloseWithBack() const { return true; }

	bool IsVisible() const { return bVisible; }

	FWHOnScreenVisibilityChanged OnVisibilityChanged;

protected:
	void SetVisible(bool bInVisible);

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bVisible = false;
};
