#include "WHToggleButton.h"
#include "Widgets/Input/SButton.h"

void UWHToggleButton::SetPressedLook(bool bInPressedLook)
{
	if (bPressedLook != bInPressedLook)
	{
		bPressedLook = bInPressedLook;
		ApplyPressedLook();
	}
}

void UWHToggleButton::SynchronizeProperties()
{
	Super::SynchronizeProperties();
	ApplyPressedLook();
}

void UWHToggleButton::ApplyPressedLook()
{
	if (!MyButton.IsValid())
	{
		return;
	}

	if (!bPressedLook)
	{
		MyButton->SetColorAndOpacity(GetColorAndOpacity());
		MyButton->SetButtonStyle(&GetStyle());
		return;
	}

	const FButtonStyle& Style = GetStyle();
	PressedLookStyle = Style;
	PressedLookStyle.Normal = Style.Pressed;
	PressedLookStyle.Hovered = Style.Pressed;
	PressedLookStyle.NormalPadding = Style.PressedPadding;
	MyButton->SetColorAndOpacity(PressedLookContentColor);
	MyButton->SetButtonStyle(&PressedLookStyle);
}
