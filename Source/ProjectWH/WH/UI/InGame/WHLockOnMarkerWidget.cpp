#include "WHLockOnMarkerWidget.h"
#include "Rendering/DrawElements.h"

int32 UWHLockOnMarkerWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const FVector2D Center = Size * 0.5f;
	const FVector2D Half = Size * 0.5f * SizeRatio;
	const TArray<FVector2D> Points = {
		Center + FVector2D(0.f, -Half.Y),
		Center + FVector2D(Half.X, 0.f),
		Center + FVector2D(0.f, Half.Y),
		Center + FVector2D(-Half.X, 0.f),
		Center + FVector2D(0.f, -Half.Y),
	};

	FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), Points,
		ESlateDrawEffect::None, Color * InWidgetStyle.GetColorAndOpacityTint(), true, Thickness);
	return LayerId + 1;
}
