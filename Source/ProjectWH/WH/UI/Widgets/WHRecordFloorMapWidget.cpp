#include "WHRecordFloorMapWidget.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "WH/UI/Core/WHUISettings.h"

void UWHRecordFloorMapWidget::SetFloorMap(const FWHFloorMapStruct& InMap)
{
	Map = InMap;
	Invalidate(EInvalidateWidgetReason::Paint);
}

int32 UWHRecordFloorMapWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	if (Map.Rooms.IsEmpty())
	{
		return LayerId;
	}

	// 방들을 감싸는 상자 (방 크기 포함)
	FBox2D Bounds(ForceInit);
	for (const FWHMapRoomStruct& Room : Map.Rooms)
	{
		Bounds += Room.Location - Room.Size * 0.5;
		Bounds += Room.Location + Room.Size * 0.5;
	}
	FVector2D Extent = Bounds.GetSize();
	// 세로가 길면 축을 바꿔 가로로 눕힌다
	const bool bSwap = Extent.Y > Extent.X;
	auto Orient = [bSwap](const FVector2D& V) { return bSwap ? FVector2D(V.Y, V.X) : V; };
	Extent = Orient(Extent);
	const FVector2D Min = Orient(Bounds.Min);

	const FVector2D WidgetSize = AllottedGeometry.GetLocalSize();
	const float Inset = 4.f;
	const FVector2D Usable = WidgetSize - FVector2D(Inset * 2.f);
	const double Scale = FMath::Min(Extent.X > 0.0 ? Usable.X / Extent.X : 1.0, Extent.Y > 0.0 ? Usable.Y / Extent.Y : 1.0);
	const FVector2D Offset = FVector2D(Inset) + (Usable - Extent * Scale) * 0.5;
	auto ToLocal = [&](const FVector2D& World) { return Offset + (Orient(World) - Min) * Scale; };

	const FWHRecordArchiveSettingsStruct& Settings = GetDefault<UWHUISettings>()->RecordArchive;

	// 통로
	TArray<FVector2D> Points;
	for (const FWHMapConnectionStruct& Connection : Map.Connections)
	{
		if (Map.Rooms.IsValidIndex(Connection.FromRoom) && Map.Rooms.IsValidIndex(Connection.ToRoom))
		{
			Points = { ToLocal(Map.Rooms[Connection.FromRoom].Location), ToLocal(Map.Rooms[Connection.ToRoom].Location) };
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None,
				Settings.ConnectionColor * InWidgetStyle.GetColorAndOpacityTint(), true, 1.5f);
		}
	}

	// 방 (가장 작은 방도 보이게 최소 4px)
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	for (const FWHMapRoomStruct& Room : Map.Rooms)
	{
		const FLinearColor* Found = Settings.RoomColors.Find(Room.RoomType);
		FLinearColor Color = Found ? *Found : Settings.RoomColors.FindRef(EWHRoomType::Normal);
		Color.A *= Room.bVisited ? 1.f : Settings.UnvisitedRoomOpacity;

		FVector2D Size = Orient(Room.Size) * Scale;
		Size.X = FMath::Max(Size.X, 4.0);
		Size.Y = FMath::Max(Size.Y, 4.0);
		const FVector2D Center = ToLocal(Room.Location);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(Center - Size * 0.5)),
			WhiteBrush, ESlateDrawEffect::None, Color * InWidgetStyle.GetColorAndOpacityTint());
	}
	return LayerId + 1;
}
