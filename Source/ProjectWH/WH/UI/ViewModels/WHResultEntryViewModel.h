#pragma once

#include "CoreMinimal.h"
#include "MVVMViewModelBase.h"
#include "Components/SlateWrapperTypes.h"
#include "Styling/SlateBrush.h"
#include "WHResultEntryViewModel.generated.h"

class UTexture2D;

/**
 * 런 결과 화면의 칸 하나. 획득 아이템 / 이번 판 해금 / 고른 증강 목록이 같이 쓴다.
 * UWHRunResultViewModel이 만들고 값을 채운다.
 */
UCLASS()
class PROJECTWH_API UWHResultEntryViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	/** Icon이 null이면 그림 칸을 숨긴다. Count가 2 이상이면 "xN", bNew면 NEW 표시 */
	void Set(const FText& InTitle, const FText& InDetail, UTexture2D* InIcon, int32 InCount, bool bNew);

protected:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FSlateBrush IconBrush;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility IconVisibility = ESlateVisibility::Collapsed;

	/** 아이템 이름 / 해금된 항목 이름 / 증강 이름 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText Title;

	/** 종류 ("유물 해금", "업적" 등). 없으면 빈 글 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText Detail;

	/** "x3". 1개면 빈 글 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText CountText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility CountVisibility = ESlateVisibility::Collapsed;

	/** 처음 얻은 항목 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility NewVisibility = ESlateVisibility::Collapsed;
};
