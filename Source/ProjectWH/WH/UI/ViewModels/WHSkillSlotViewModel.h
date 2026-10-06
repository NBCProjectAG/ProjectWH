#pragma once

#include "CoreMinimal.h"
#include "MVVMViewModelBase.h"
#include "WHSkillSlotViewModel.generated.h"

/**
 * 스킬 슬롯 하나. UWHSkillBarViewModel이 만들고 값을 채운다.
 * 쿨타임 게이지: 쿨타임이 시작되면 CooldownSerial이 1 늘어난다. WBP는 이 값이 바뀔 때
 * 남은 시간/전체 시간으로 원형 마스크 애니메이션을 한 번 재생한다 (매 프레임 계산 없음).
 */
UCLASS()
class PROJECTWH_API UWHSkillSlotViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	void SetKeyText(const FText& InKeyText) { UE_MVVM_SET_PROPERTY_VALUE(KeyText, InKeyText); }
	void SetLocked(bool bInLocked) { UE_MVVM_SET_PROPERTY_VALUE(bLocked, bInLocked); }

	/** 새 쿨타임 시작 (또는 서버 보정으로 남은 시간이 바뀜) */
	void StartCooldown(float InRemaining, float InDuration);
	void ClearCooldown();
	void SetRemainingSeconds(int32 InSeconds) { UE_MVVM_SET_PROPERTY_VALUE(RemainingSeconds, InSeconds); }

protected:
	/** 조작 키 표시 (예: "1") */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	FText KeyText;

	/** 원소를 아직 안 골라서 못 쓰는 상태 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bLocked = false;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	bool bOnCooldown = false;

	/** 쿨타임이 시작된 순간의 남은 시간 (초) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float CooldownRemaining = 0.f;

	/** 쿨타임 전체 길이 (초) */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	float CooldownDuration = 0.f;

	/** 쿨타임이 시작될 때마다 1씩 증가. WBP는 이 값이 바뀌면 게이지 애니메이션을 재생한다 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	int32 CooldownSerial = 0;

	/** 남은 초 (올림). 0이면 숫자 숨김 */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "WH|UI")
	int32 RemainingSeconds = 0;
};
