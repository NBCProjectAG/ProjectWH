#include "WHUISettings.h"
#include "WH/PCG/WHFloorMapComponent.h"

#define LOCTEXT_NAMESPACE "WHFloorMap"

namespace
{
	/** 명세의 sRGB 헥스 + 불투명도 */
	FLinearColor Hex(uint8 R, uint8 G, uint8 B, float Alpha = 1.0f)
	{
		return FLinearColor(FColor(R, G, B)).CopyWithNewOpacity(Alpha);
	}

	void SetRing(FWHFloorMapNodeStyleStruct& Style, const FLinearColor& Top, const FLinearColor& Upper, const FLinearColor& Lower, const FLinearColor& Bottom)
	{
		Style.RingTop = Top;
		Style.RingUpper = Upper;
		Style.RingLower = Lower;
		Style.RingBottom = Bottom;
	}

	void SetRing(FWHFloorMapNodeStyleStruct& Style, const FLinearColor& Solid)
	{
		SetRing(Style, Solid, Solid, Solid, Solid);
	}
}

FWHFloorMapSettingsStruct::FWHFloorMapSettingsStruct()
{
	TitleFormat = LOCTEXT("TitleFormat", "{0}층");
	CloseLabel = LOCTEXT("Close", "닫기");
	TitleFont.Size = 26;
	SmallFont.Size = 12;
	TooltipNameFont.Size = 15;
	TooltipDescriptionFont.Size = 12;

	const FLinearColor Gold = Hex(0xC9, 0xA4, 0x5C);
	const FLinearColor Glow = Hex(0xF3, 0xDC, 0xA4);

	BackgroundTop = Hex(0x1A, 0x1A, 0x26, 0.88f);
	BackgroundBottom = Hex(0x08, 0x08, 0x0D, 0.78f);
	BorderColor = Gold;
	BorderBandColor = Hex(0x08, 0x08, 0x0D, 0.8f);
	InnerLineColor = Gold.CopyWithNewOpacity(0.35f);

	TitleColor = Hex(0xF6, 0xE2, 0xAC);
	KeycapBackground = Hex(0x0D, 0x0B, 0x12);
	KeycapTextColor = Hex(0xEF, 0xE7, 0xD6);
	SubTextColor = Hex(0xA9, 0x9D, 0x86);
	DividerLineColor = Gold;
	DividerDiamondColor = Hex(0xE8, 0xCD, 0x8E);

	NodeInnerCenter = Hex(0x3B, 0x35, 0x50);
	NodeInnerEdge = Hex(0x0C, 0x0B, 0x12, 0.78f);
	MarkerColor = Glow;

	// 금 그라데이션: 위→아래 #F6E2AC 0% → #C9A45C 40% → #9B7634 70% → #E2C27E 100%
	const FLinearColor GoldTop = Hex(0xF6, 0xE2, 0xAC);
	const FLinearColor GoldLower = Hex(0x9B, 0x76, 0x34);
	const FLinearColor GoldBottom = Hex(0xE2, 0xC2, 0x7E);

	CurrentNode.Label = LOCTEXT("Current", "현재 위치");
	SetRing(CurrentNode, GoldTop, Gold, GoldLower, GoldBottom);
	CurrentNode.RingWidth = 5.0f;
	CurrentNode.IconColor = Hex(0xFF, 0xFB, 0xE0);
	CurrentNode.GlowColor = Glow.CopyWithNewOpacity(0.6f);
	CurrentNode.GlowBlur = 27.0f;
	CurrentNode.bMarker = true;

	VisitedNode.Label = LOCTEXT("Visited", "지나온 방");
	SetRing(VisitedNode, GoldTop, Gold, GoldLower, GoldBottom);
	VisitedNode.RingWidth = 4.0f;
	VisitedNode.IconColor = GoldTop;
	VisitedNode.GlowColor = Glow.CopyWithNewOpacity(0.35f);
	VisitedNode.GlowBlur = 14.0f;

	// 밝은 금 #FFF3CF → #F3DCA4
	const FLinearColor BrightTop = Hex(0xFF, 0xF3, 0xCF);
	AvailableNode.Label = LOCTEXT("Available", "갈 수 있는 방");
	SetRing(AvailableNode, BrightTop, FMath::Lerp(BrightTop, Glow, 0.4f), FMath::Lerp(BrightTop, Glow, 0.7f), Glow);
	AvailableNode.RingWidth = 3.0f;
	AvailableNode.IconColor = KeycapTextColor;
	AvailableNode.GlowColor = Glow.CopyWithNewOpacity(0.35f);
	AvailableNode.GlowBlur = 8.0f;
	AvailableNode.PulseSeconds = 1.6f;
	AvailableNode.PulseGlowBlur = 27.0f;
	AvailableNode.PulseGlowAlpha = 0.9f;

	LockedNode.Label = LOCTEXT("Locked", "아직 못 간 방");
	SetRing(LockedNode, Gold.CopyWithNewOpacity(0.4f));
	LockedNode.RingWidth = 3.0f;
	LockedNode.IconColor = SubTextColor;

	SkippedNode.Label = LOCTEXT("Skipped", "고르지 않은 방");
	SetRing(SkippedNode, Hex(0x2A, 0x27, 0x33));
	SkippedNode.RingWidth = 3.0f;
	SkippedNode.IconColor = Hex(0x89, 0x89, 0x89);
	SkippedNode.Opacity = 0.4f;
	SkippedNode.bShadow = false;

	TraveledLine.Thickness = 4.0f;
	TraveledLine.Color = Gold;
	TraveledLine.GlowColor = Glow.CopyWithNewOpacity(0.5f);
	TraveledLine.GlowBlur = 8.0f;

	AvailableLine.Thickness = 4.0f;
	AvailableLine.Color = Glow;
	AvailableLine.GlowColor = Glow.CopyWithNewOpacity(0.6f);
	AvailableLine.GlowBlur = 8.0f;
	AvailableLine.bDashed = true;

	LockedLine.Thickness = 3.0f;
	LockedLine.Color = Gold.CopyWithNewOpacity(0.3f);

	BrokenLine.Thickness = 3.0f;
	BrokenLine.Color = Hex(0x2A, 0x27, 0x33);
	BrokenLine.Opacity = 0.5f;

	TooltipBackground = Hex(0x0A, 0x09, 0x08, 0.95f);
	TooltipBorder = Hex(0xA8, 0x90, 0x60, 0.4f);
	TooltipDividerColor = Gold.CopyWithNewOpacity(0.35f);
	TooltipNameColor = Hex(0xDA, 0xD3, 0xC5);
	TooltipDescriptionColor = Hex(0xB8, 0xB0, 0xA2);
}

const FWHFloorMapRoomDisplayStruct& FWHFloorMapSettingsStruct::GetRoomDisplay(const FWHFloorMapNodeStruct* Node) const
{
	if (!Node || Node->bUnknown)
	{
		return UnknownRoom;
	}
	const FWHFloorMapRoomDisplayStruct* Display = RoomTypes.Find(Node->RoomType);
	if (!Display)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHFloorMap] No display entry for room type %s (Project Settings > WH UI > Floor Map > Room Types)"),
			*UEnum::GetValueAsString(Node->RoomType));
	}
	return Display ? *Display : UnknownRoom;
}

#undef LOCTEXT_NAMESPACE
