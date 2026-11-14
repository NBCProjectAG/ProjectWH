#include "WHMenuItemButton.h"
#include "Containers/Ticker.h"

namespace
{
	// 화면에 붙기까지 기다리는 프레임 수 (보통 1)
	constexpr int32 MaxFocusRetries = 10;
}

void UWHMenuItemButton::SetFocusWhenSelected(bool bInSelected)
{
	bWantsFocus = bInSelected;
	FocusRetries = 0;
	TryTakeFocus();
}

TSharedRef<SWidget> UWHMenuItemButton::RebuildWidget()
{
	TSharedRef<SWidget> Widget = Super::RebuildWidget();
	OnReceivedFocus.BindUObject(this, &ThisClass::HandleReceivedFocus);
	if (!IsDesignTime())
	{
		OnHovered.AddUniqueDynamic(this, &ThisClass::HandleHovered);
	}
	return Widget;
}

void UWHMenuItemButton::HandleHovered()
{
	if (GetIsEnabled() && !HasKeyboardFocus())
	{
		SetKeyboardFocus();
	}
}

void UWHMenuItemButton::HandleReceivedFocus()
{
	OnFocused.Broadcast();
}

void UWHMenuItemButton::TryTakeFocus()
{
	if (!bWantsFocus || !GetIsEnabled() || HasKeyboardFocus())
	{
		return;
	}

	SetKeyboardFocus();
	if (!HasKeyboardFocus() && FocusRetries++ < MaxFocusRetries)
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
		{
			TryTakeFocus();
			return false;
		}));
	}
}
