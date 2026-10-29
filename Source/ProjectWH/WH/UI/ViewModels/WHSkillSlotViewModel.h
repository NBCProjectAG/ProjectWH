#pragma once

#include "CoreMinimal.h"
#include "MVVMViewModelBase.h"
#include "Components/SlateWrapperTypes.h"
#include "WHSkillSlotViewModel.generated.h"

class UTexture2D;

/**
 * 스킬 슬롯 하나. UWHSkillBarViewModel이 만들고 값을 채운다.
 * WBP에서 바로 꽂을 수 있는 값(텍스트, 표시 여부)으로 내보낸다.
 */
UCLASS()
class PROJECTWH_API UWHSkillSlotViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void SetIcon(UTexture2D* InIcon) { UE_MVVM_SET_PROPERTY_VALUE(Icon, InIcon); }
	void SetKeyText(const FText& InKeyText) { UE_MVVM_SET_PROPERTY_VALUE(KeyText, InKeyText); }
	void SetRarityColor(const FLinearColor& InColor) { UE_MVVM_SET_PROPERTY_VALUE(RarityColor, InColor); }
	void SetLocked(bool bLocked) { UE_MVVM_SET_PROPERTY_VALUE(LockVisibility, bLocked ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed); }

	/** 쿨타임 진행 갱신. Remaining <= 0이면 쿨타임 끝 */
	void SetCooldown(float Remaining, float Duration);

protected:
	/** 슬롯 테두리 색 = 지금 스킬의 증강 등급색 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FLinearColor RarityColor = FLinearColor(0.55f, 0.55f, 0.55f, 1.0f);

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	TObjectPtr<UTexture2D> Icon;

	/** 조작 키 표시 (예: "1") */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText KeyText;

	/** 원소를 아직 안 골라서 못 쓰는 상태면 어둡게 덮는 이미지 표시 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	ESlateVisibility LockVisibility = ESlateVisibility::Collapsed;

	/** 0~1. 아직 남은 비율 (원형 마스크) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float CooldownPercent = 0.f;

	/** 남은 초 (올림). 쿨타임이 아니면 빈 문자열 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText RemainingText;

private:
	int32 LastRemainingSeconds = 0;
};
