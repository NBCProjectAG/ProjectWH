#include "WHSkillSlotViewModel.h"

void UWHSkillSlotViewModel::StartCooldown(float InRemaining, float InDuration)
{
	UE_MVVM_SET_PROPERTY_VALUE(CooldownRemaining, InRemaining);
	UE_MVVM_SET_PROPERTY_VALUE(CooldownDuration, InDuration);
	UE_MVVM_SET_PROPERTY_VALUE(bOnCooldown, true);
	UE_MVVM_SET_PROPERTY_VALUE(RemainingSeconds, FMath::CeilToInt(InRemaining));
	// 위 값들이 다 바뀐 뒤에 알려야 WBP가 새 값으로 애니메이션을 재생한다
	UE_MVVM_SET_PROPERTY_VALUE(CooldownSerial, CooldownSerial + 1);
}

void UWHSkillSlotViewModel::ClearCooldown()
{
	UE_MVVM_SET_PROPERTY_VALUE(bOnCooldown, false);
	UE_MVVM_SET_PROPERTY_VALUE(RemainingSeconds, 0);
}
