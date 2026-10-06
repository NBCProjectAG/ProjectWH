#include "WHSkillSlotViewModel.h"
#include "Engine/Texture2D.h"

void UWHSkillSlotViewModel::SetCooldown(float Remaining, float Duration)
{
	const bool bOnCooldown = Remaining > 0.f && Duration > 0.f;
	UE_MVVM_SET_PROPERTY_VALUE(CooldownPercent, bOnCooldown ? FMath::Clamp(Remaining / Duration, 0.f, 1.f) : 0.f);

	// 텍스트는 초가 바뀔 때만 새로 만든다 (FText는 매번 새 값으로 취급됨)
	const int32 Seconds = bOnCooldown ? FMath::CeilToInt(Remaining) : 0;
	if (Seconds != LastRemainingSeconds)
	{
		LastRemainingSeconds = Seconds;
		UE_MVVM_SET_PROPERTY_VALUE(RemainingText, Seconds > 0 ? FText::AsNumber(Seconds) : FText::GetEmpty());
	}
}
