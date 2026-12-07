#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WH/Record/WHRecordTypes.h"
#include "WHRecordFloorMapWidget.generated.h"

/**
 * 기록 보관소 시드 탭의 층 지도 한 칸. 방은 종류별 색 네모, 들어가지 않은 방은 흐리게, 통로는 선.
 * 방 위치(월드 XY)를 위젯 크기에 맞춰 그린다 (긴 쪽이 가로가 되게 돌린다). 색은 UWHUISettings.RecordArchive.
 */
UCLASS()
class PROJECTWH_API UWHRecordFloorMapWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void SetFloorMap(const FWHFloorMapStruct& InMap);

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	FWHFloorMapStruct Map;
};
