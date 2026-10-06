#pragma once

#include "CoreMinimal.h"
#include "MVVMViewModelBase.h"
#include "WHViewModelBase.generated.h"

class APlayerController;

/**
 * UI 매니저가 만들고 로컬 플레이어 컨트롤러에 연결하는 뷰모델의 공통 부모.
 * 레벨이 바뀌어 컨트롤러가 바뀌면 Unbind → Bind가 다시 불린다.
 * 데이터는 이벤트(ASC 델리게이트, 복제 OnRep, 클라에서 발행되는 GMR)로만 받는다. 폴링 금지.
 */
UCLASS(Abstract)
class PROJECTWH_API UWHViewModelBase : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	virtual void Bind(APlayerController* InController) { Controller = InController; }
	virtual void Unbind() { Controller.Reset(); }

protected:
	APlayerController* GetController() const { return Controller.Get(); }

	/** 서버 시계 기준 현재 시각 (복제된 마감 시각과 비교할 때) */
	double GetServerTimeSeconds() const;

	TWeakObjectPtr<APlayerController> Controller;
};
