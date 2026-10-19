#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHLockOnMarkerWidget.generated.h"

/** 락온 대상 표시. 그림 에셋 없이 마름모 테두리를 그린다 (UWHLockOnComponent가 대상에 붙인다) */
UCLASS()
class PROJECTWH_API UWHLockOnMarkerWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	UPROPERTY(EditAnywhere, Category = "WH|LockOn")
	FLinearColor Color = FLinearColor(1.f, 0.85f, 0.4f, 1.f);

	UPROPERTY(EditAnywhere, Category = "WH|LockOn", meta = (ClampMin = "0.5"))
	float Thickness = 2.5f;

	/** 위젯 크기 대비 마름모 크기 (0~1) */
	UPROPERTY(EditAnywhere, Category = "WH|LockOn", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float SizeRatio = 0.6f;
};
