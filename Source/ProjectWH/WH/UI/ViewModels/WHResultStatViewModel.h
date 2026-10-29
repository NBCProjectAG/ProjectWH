#pragma once

#include "CoreMinimal.h"
#include "MVVMViewModelBase.h"
#include "Components/SlateWrapperTypes.h"
#include "WHResultStatViewModel.generated.h"

/**
 * 런 결과 화면 통계 목록의 한 줄. 구역 제목 줄("전투", "탐험" 등)도 같은 클래스.
 * UWHRunResultViewModel이 만들고 값을 채운다.
 */
UCLASS()
class PROJECTWH_API UWHResultStatViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void SetRow(const FText& InLabel, const FText& InValue, bool bNewRecord);
	void SetHeader(const FText& InLabel);

protected:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText Label;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText Value;

	/** 통계 값 줄 (제목 줄이면 숨김) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility RowVisibility = ESlateVisibility::SelfHitTestInvisible;

	/** 구역 제목 줄 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility HeaderVisibility = ESlateVisibility::Collapsed;

	/** 한 판 최고 기록 갱신 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility NewRecordVisibility = ESlateVisibility::Collapsed;
};
