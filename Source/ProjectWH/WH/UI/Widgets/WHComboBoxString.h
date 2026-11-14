#pragma once

#include "CoreMinimal.h"
#include "Components/ComboBoxString.h"
#include "WHComboBoxString.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWHOnComboIndexPickedDelegate);

/**
 * MVVM으로 쓰는 드롭다운 (설정 화면 해상도·화면 모드).
 *  - 목록은 SetOptionList에 바인딩 (엔진 콤보는 한 번에 목록을 넣는 함수가 없다).
 *  - 사용자가 고르면 PickedIndex를 채우고 OnIndexPicked. 엔진 OnSelectionChanged는 MVVM 뷰 이벤트로 못 받아서(5.7) 대신 쓴다.
 *  - 코드에서 SetSelectedIndex로 바꿀 때는 OnIndexPicked가 안 나간다.
 */
UCLASS()
class PROJECTWH_API UWHComboBoxString : public UComboBoxString
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "WH|UI")
	void SetOptionList(const TArray<FString>& InOptions);

	/** 마지막으로 사용자가 고른 줄 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|UI")
	int32 PickedIndex = INDEX_NONE;

	UPROPERTY(BlueprintAssignable, Category = "WH|UI")
	FWHOnComboIndexPickedDelegate OnIndexPicked;

protected:
	virtual void HandleSelectionChanged(TSharedPtr<FString> Item, ESelectInfo::Type SelectionType) override;
};
