#include "WHFloorMapWidget.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Styling/CoreStyle.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Core/Flow/WHRunStateManagerComponent.h"
#include "WH/Core/WHGameState.h"
#include "WH/PCG/WHFloorMapComponent.h"
#include "WH/UI/Core/WHUIManagerSubsystem.h"
#include "WH/UI/Core/WHUISettings.h"

#define LOCTEXT_NAMESPACE "WHFloorMap"

namespace
{
	const FWHFloorMapSettingsStruct& FloorMapSettings()
	{
		return GetDefault<UWHUISettings>()->FloorMap;
	}

	FSlateFontInfo ResolveFont(const FSlateFontInfo& Font)
	{
		return Font.HasValidFont() ? Font : FCoreStyle::GetDefaultFontStyle("Regular", Font.Size);
	}

	UTextBlock* MakeText(UWidgetTree* Tree, const FSlateFontInfo& Font, const FLinearColor& Color, const FText& Text)
	{
		UTextBlock* Block = Tree->ConstructWidget<UTextBlock>();
		Block->SetFont(ResolveFont(Font));
		Block->SetColorAndOpacity(FSlateColor(Color));
		Block->SetText(Text);
		return Block;
	}

	UMaterialInstanceDynamic* MakeMaterial(UMaterialInterface* Material, UObject* Outer)
	{
		return Material ? UMaterialInstanceDynamic::Create(Material, Outer) : nullptr;
	}

	/** 머티리얼을 그리는 이미지 (머티리얼이 없으면 빈 이미지) */
	UImage* MakeImage(UWidgetTree* Tree, UMaterialInstanceDynamic* Material, const FVector2D& Size)
	{
		UImage* Image = Tree->ConstructWidget<UImage>();
		if (Material)
		{
			Image->SetBrushFromMaterial(Material);
		}
		else
		{
			Image->SetColorAndOpacity(FLinearColor::Transparent);
		}
		Image->SetDesiredSizeOverride(Size);
		Image->SetVisibility(ESlateVisibility::HitTestInvisible);
		return Image;
	}

	UCanvasPanelSlot* PlaceCentered(UCanvasPanel* Canvas, UWidget* Widget, const FVector2D& Center, const FVector2D& Size)
	{
		UCanvasPanelSlot* CanvasSlot = Canvas->AddChildToCanvas(Widget);
		CanvasSlot->SetAlignment(FVector2D(0.5, 0.5));
		CanvasSlot->SetPosition(Center);
		CanvasSlot->SetSize(Size);
		return CanvasSlot;
	}

	void SetAccessibleName(UWidget* Widget, const FText& Text)
	{
#if WITH_ACCESSIBILITY
		Widget->TakeWidget()->SetAccessibleBehavior(EAccessibleBehavior::Custom, Text);
#endif
	}
}

UWHFloorMapWidget::UWHFloorMapWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

void UWHFloorMapWidget::Toggle(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController())
	{
		return;
	}
	UWHUIManagerSubsystem* UIManager = ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(PC->GetLocalPlayer());
	if (!UIManager)
	{
		return;
	}

	TArray<UUserWidget*> Open;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PC, Open, StaticClass(), true);
	if (Open.Num() > 0)
	{
		for (UUserWidget* Widget : Open)
		{
			UIManager->PopWidget(Widget);
		}
		return;
	}

	// 탑 안에서 런 중(층 진행·화톳불)일 때만 연다. 허브·대기·결과 화면에서는 열지 않는다
	const AWHGameState* GS = PC->GetWorld()->GetGameState<AWHGameState>();
	const UWHRunStateManagerComponent* RunState = GS ? GS->GetRunStateManagerComponent() : nullptr;
	const EWHRunPhaseType Phase = RunState ? RunState->GetCurrentPhaseType() : EWHRunPhaseType::None;
	if (Phase != EWHRunPhaseType::Floor && Phase != EWHRunPhaseType::Bonfire)
	{
		return;
	}
	const UWHFloorMapComponent* FloorMap = GS->GetFloorMapComponent();
	if (!FloorMap || FloorMap->GetNodes().IsEmpty())
	{
		return;
	}
	UIManager->PushWidget(EWHUILayerType::Menu, StaticClass(), /*bBlockGameInput*/ true);
}

void UWHFloorMapWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	const FWHFloorMapSettingsStruct& Map = FloorMapSettings();
	NodeMaterial = Map.NodeMaterial.LoadSynchronous();
	LineMaterial = Map.LineMaterial.LoadSynchronous();
	MarkerMaterial = Map.MarkerMaterial.LoadSynchronous();
	OpenSound = GetDefault<UWHUISettings>()->FloorMapOpenSound.LoadSynchronous();
	BuildLayout();
}

void UWHFloorMapWidget::NativeConstruct()
{
	Super::NativeConstruct();
	UGameplayStatics::PlaySound2D(this, OpenSound);

	MapUpdatedListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
		WHMessageTags::Map_Updated, this, &UWHFloorMapWidget::HandleMapUpdated);
	RebuildGraph();
}

void UWHFloorMapWidget::NativeDestruct()
{
	UGameplayMessageSubsystem::Get(this).UnregisterListener(MapUpdatedListener);
	Super::NativeDestruct();
}

void UWHFloorMapWidget::BuildLayout()
{
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return;
	}
	const FWHFloorMapSettingsStruct& Map = FloorMapSettings();

	// 화면 정가운데 창 하나
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;

	UOverlay* Window = WidgetTree->ConstructWidget<UOverlay>();
	if (UCanvasPanelSlot* WindowSlot = Root->AddChildToCanvas(Window))
	{
		WindowSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		WindowSlot->SetAlignment(FVector2D(0.5, 0.5));
		WindowSlot->SetSize(Map.WindowSize);
	}

	// 배경 그라데이션 + 이중 테두리
	UMaterialInstanceDynamic* Frame = MakeMaterial(Map.FrameMaterial.LoadSynchronous(), this);
	if (Frame)
	{
		Frame->SetVectorParameterValue(TEXT("Size"), FLinearColor(Map.WindowSize.X, Map.WindowSize.Y, 0.f));
		Frame->SetVectorParameterValue(TEXT("BackgroundTop"), Map.BackgroundTop);
		Frame->SetVectorParameterValue(TEXT("BackgroundBottom"), Map.BackgroundBottom);
		Frame->SetVectorParameterValue(TEXT("BorderColor"), Map.BorderColor);
		Frame->SetVectorParameterValue(TEXT("BandColor"), Map.BorderBandColor);
		Frame->SetVectorParameterValue(TEXT("InnerLineColor"), Map.InnerLineColor);
		Frame->SetScalarParameterValue(TEXT("InnerInset"), Map.InnerLineInset);
	}
	UImage* FrameImage = MakeImage(WidgetTree, Frame, Map.WindowSize);
	if (UOverlaySlot* FrameSlot = Window->AddChildToOverlay(FrameImage))
	{
		FrameSlot->SetHorizontalAlignment(HAlign_Fill);
		FrameSlot->SetVerticalAlignment(VAlign_Fill);
	}

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	if (UOverlaySlot* ColumnSlot = Window->AddChildToOverlay(Column))
	{
		ColumnSlot->SetHorizontalAlignment(HAlign_Fill);
		ColumnSlot->SetVerticalAlignment(VAlign_Fill);
		ColumnSlot->SetPadding(FMargin(Map.HeaderSidePadding, Map.HeaderTop, Map.HeaderSidePadding, 0.f));
	}

	// 머리: 가운데 제목, 오른쪽 위 [Tab] 닫기
	UOverlay* Header = WidgetTree->ConstructWidget<UOverlay>();
	Column->AddChildToVerticalBox(Header);

	FSlateFontInfo TitleFont = ResolveFont(Map.TitleFont);
	TitleFont.LetterSpacing = Map.TitleLetterSpacing;
	TitleText = MakeText(WidgetTree, TitleFont, Map.TitleColor, FText::GetEmpty());
	TitleText->SetShadowOffset(Map.TitleShadowOffset);
	TitleText->SetShadowColorAndOpacity(Map.TitleShadowColor);
	if (UOverlaySlot* TitleSlot = Header->AddChildToOverlay(TitleText))
	{
		TitleSlot->SetHorizontalAlignment(HAlign_Center);
		TitleSlot->SetVerticalAlignment(VAlign_Center);
	}

	UHorizontalBox* CloseHint = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (UOverlaySlot* HintSlot = Header->AddChildToOverlay(CloseHint))
	{
		HintSlot->SetHorizontalAlignment(HAlign_Right);
		HintSlot->SetVerticalAlignment(VAlign_Center);
	}
	USizeBox* KeycapBox = WidgetTree->ConstructWidget<USizeBox>();
	KeycapBox->SetHeightOverride(Map.KeycapHeight);
	UBorder* Keycap = WidgetTree->ConstructWidget<UBorder>();
	Keycap->SetBrush(FSlateRoundedBoxBrush(Map.KeycapBackground, 0.f, Map.BorderColor, 1.f));
	Keycap->SetPadding(Map.KeycapPadding);
	Keycap->SetVerticalAlignment(VAlign_Center);
	Keycap->SetContent(MakeText(WidgetTree, Map.SmallFont, Map.KeycapTextColor, GetToggleKeyText()));
	KeycapBox->SetContent(Keycap);
	if (UHorizontalBoxSlot* KeySlot = CloseHint->AddChildToHorizontalBox(KeycapBox))
	{
		KeySlot->SetVerticalAlignment(VAlign_Center);
		KeySlot->SetPadding(FMargin(0.f, 0.f, Map.KeycapGap, 0.f));
	}
	if (UHorizontalBoxSlot* CloseSlot = CloseHint->AddChildToHorizontalBox(MakeText(WidgetTree, Map.SmallFont, Map.SubTextColor, Map.CloseLabel)))
	{
		CloseSlot->SetVerticalAlignment(VAlign_Center);
	}

	// 구분선 (선이 이미지 세로 가운데라 간격은 선 기준)
	const float DividerHalf = (Map.DividerSize.Y - 1.f) * 0.5f;
	UMaterialInstanceDynamic* Divider = MakeMaterial(Map.DividerMaterial.LoadSynchronous(), this);
	if (Divider)
	{
		Divider->SetVectorParameterValue(TEXT("Size"), FLinearColor(Map.DividerSize.X, Map.DividerSize.Y, 0.f));
		Divider->SetVectorParameterValue(TEXT("LineColor"), Map.DividerLineColor);
		Divider->SetVectorParameterValue(TEXT("DiamondColor"), Map.DividerDiamondColor);
	}
	if (UVerticalBoxSlot* DividerSlot = Column->AddChildToVerticalBox(MakeImage(WidgetTree, Divider, Map.DividerSize)))
	{
		DividerSlot->SetHorizontalAlignment(HAlign_Center);
		DividerSlot->SetPadding(FMargin(0.f, Map.DividerGap - DividerHalf, 0.f, 0.f));
	}

	// 연결도
	USizeBox* GraphBox = WidgetTree->ConstructWidget<USizeBox>();
	GraphBox->SetWidthOverride(Map.GraphSize.X);
	GraphBox->SetHeightOverride(Map.GraphSize.Y);
	// 위젯·패널·그림이 모두 마우스를 통과시키므로, 연결도 영역만 맞게 해야 마우스 이동이 이 위젯까지 올라온다 (노드 툴팁)
	GraphBox->SetVisibility(ESlateVisibility::Visible);
	GraphCanvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	GraphBox->SetContent(GraphCanvas);
	if (UVerticalBoxSlot* GraphSlot = Column->AddChildToVerticalBox(GraphBox))
	{
		GraphSlot->SetHorizontalAlignment(HAlign_Center);
		GraphSlot->SetPadding(FMargin(0.f, Map.GraphGap - DividerHalf, 0.f, 0.f));
	}

	// 툴팁 (연결도 위에 띄운다. 마우스 입력은 막지 않는다)
	Tooltip = WidgetTree->ConstructWidget<UBorder>();
	Tooltip->SetBrush(FSlateRoundedBoxBrush(Map.TooltipBackground, 0.f, Map.TooltipBorder, 1.f));
	Tooltip->SetPadding(Map.TooltipPadding);
	Tooltip->SetVisibility(ESlateVisibility::Collapsed);
	const float TextWidth = Map.TooltipWidth - Map.TooltipPadding.Left - Map.TooltipPadding.Right;
	USizeBox* TooltipWidthBox = WidgetTree->ConstructWidget<USizeBox>();
	TooltipWidthBox->SetWidthOverride(TextWidth);
	Tooltip->SetContent(TooltipWidthBox);
	UVerticalBox* TooltipColumn = WidgetTree->ConstructWidget<UVerticalBox>();
	TooltipWidthBox->SetContent(TooltipColumn);

	TooltipName = MakeText(WidgetTree, Map.TooltipNameFont, Map.TooltipNameColor, FText::GetEmpty());
	TooltipName->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* NameSlot = TooltipColumn->AddChildToVerticalBox(TooltipName))
	{
		NameSlot->SetHorizontalAlignment(HAlign_Fill);
	}
	UImage* TooltipLine = WidgetTree->ConstructWidget<UImage>();
	TooltipLine->SetColorAndOpacity(Map.TooltipDividerColor);
	TooltipLine->SetDesiredSizeOverride(FVector2D(TextWidth, 1.0));
	if (UVerticalBoxSlot* LineSlot = TooltipColumn->AddChildToVerticalBox(TooltipLine))
	{
		LineSlot->SetHorizontalAlignment(HAlign_Fill);
		LineSlot->SetPadding(FMargin(0.f, Map.TooltipDividerSpacing));
	}
	TooltipDescription = MakeText(WidgetTree, Map.TooltipDescriptionFont, Map.TooltipDescriptionColor, FText::GetEmpty());
	TooltipDescription->SetJustification(ETextJustify::Center);
	TooltipDescription->SetAutoWrapText(true);
	TooltipColumn->AddChildToVerticalBox(TooltipDescription);
}

const UWHFloorMapComponent* UWHFloorMapWidget::GetFloorMap() const
{
	const AWHGameState* GS = GetWorld() ? GetWorld()->GetGameState<AWHGameState>() : nullptr;
	return GS ? GS->GetFloorMapComponent() : nullptr;
}

const FWHFloorMapRoomDisplayStruct& UWHFloorMapWidget::GetRoomDisplay(int32 NodeId) const
{
	const UWHFloorMapComponent* FloorMap = GetFloorMap();
	return FloorMapSettings().GetRoomDisplay(FloorMap && FloorMap->GetNodes().IsValidIndex(NodeId) ? &FloorMap->GetNodes()[NodeId] : nullptr);
}

const FWHFloorMapNodeStyleStruct& UWHFloorMapWidget::GetNodeStyle(ENodeState State) const
{
	const FWHFloorMapSettingsStruct& Map = FloorMapSettings();
	switch (State)
	{
	case ENodeState::Current:	return Map.CurrentNode;
	case ENodeState::Visited:	return Map.VisitedNode;
	case ENodeState::Available:	return Map.AvailableNode;
	case ENodeState::Locked:	return Map.LockedNode;
	default:					return Map.SkippedNode;
	}
}

UMaterialInstanceDynamic* UWHFloorMapWidget::MakeNodeMaterial(const FWHFloorMapNodeStyleStruct& Style, float Diameter, float GlowPadding, float Scale)
{
	const FWHFloorMapSettingsStruct& Map = FloorMapSettings();
	UMaterialInstanceDynamic* Material = MakeMaterial(NodeMaterial, this);
	if (!Material)
	{
		return nullptr;
	}
	Material->SetScalarParameterValue(TEXT("QuadSize"), Diameter + GlowPadding * 2.f);
	Material->SetScalarParameterValue(TEXT("Diameter"), Diameter);
	Material->SetScalarParameterValue(TEXT("RingWidth"), FMath::Max(Style.RingWidth * Scale, FMath::Min(Style.RingWidth, 1.5f)));
	Material->SetVectorParameterValue(TEXT("RingTop"), Style.RingTop);
	Material->SetVectorParameterValue(TEXT("RingUpper"), Style.RingUpper);
	Material->SetVectorParameterValue(TEXT("RingLower"), Style.RingLower);
	Material->SetVectorParameterValue(TEXT("RingBottom"), Style.RingBottom);
	Material->SetVectorParameterValue(TEXT("InnerCenter"), Map.NodeInnerCenter);
	Material->SetVectorParameterValue(TEXT("InnerEdge"), Map.NodeInnerEdge);
	Material->SetVectorParameterValue(TEXT("GlowColor"), Style.GlowColor);
	Material->SetScalarParameterValue(TEXT("GlowBlur"), Style.GlowBlur * Scale);
	Material->SetScalarParameterValue(TEXT("PulseSeconds"), Style.PulseSeconds);
	Material->SetScalarParameterValue(TEXT("PulseGlowBlur"), Style.PulseGlowBlur * Scale);
	Material->SetScalarParameterValue(TEXT("PulseGlowAlpha"), Style.PulseGlowAlpha);
	Material->SetVectorParameterValue(TEXT("ShadowColor"), Style.bShadow ? Map.NodeShadowColor : FLinearColor::Transparent);
	Material->SetScalarParameterValue(TEXT("ShadowOffset"), Map.NodeShadowOffset * Scale);
	Material->SetScalarParameterValue(TEXT("ShadowBlur"), Map.NodeShadowBlur * Scale);
	Material->SetScalarParameterValue(TEXT("Opacity"), Style.Opacity);
	return Material;
}

FVector2D UWHFloorMapWidget::GetNodeCenter(int32 Row, int32 Column, int32 RowCount) const
{
	const FWHFloorMapSettingsStruct& Map = FloorMapSettings();
	const float X = Map.GraphSize.X * 0.5f + (Column - (RowCount - 1) * 0.5f) * Map.ColumnSpacing;
	const float Y = Map.GraphSize.Y - Map.RowBottomMargin - Row * Map.RowSpacing;
	return FVector2D(X, Y);
}

void UWHFloorMapWidget::RebuildGraph()
{
	if (!GraphCanvas)
	{
		return;
	}
	GraphCanvas->ClearChildren();
	NodeHits.Reset();
	NodeStates.Reset();

	const UWHFloorMapComponent* FloorMap = GetFloorMap();
	if (!FloorMap)
	{
		return;
	}
	const FWHFloorMapSettingsStruct& Map = FloorMapSettings();
	if (TitleText)
	{
		// 런 밖(층 0)이면 비운다
		const AWHGameState* GS = GetWorld()->GetGameState<AWHGameState>();
		const int32 Floor = GS ? GS->GetCurrentFloor() : 0;
		TitleText->SetText(Floor > 0 ? FText::Format(Map.TitleFormat, Floor) : FText::GetEmpty());
	}

	const TArray<FWHFloorMapNodeStruct>& Nodes = FloorMap->GetNodes();
	const TArray<FWHFloorMapEdgeStruct>& Edges = FloorMap->GetEdges();
	const TArray<int32>& Path = FloorMap->GetVisitedPath();
	const int32 Current = Path.IsEmpty() ? INDEX_NONE : Path.Last();
	const int32 CurrentRow = Nodes.IsValidIndex(Current) ? Nodes[Current].Row : INDEX_NONE;
	const bool bCleared = FloorMap->IsCurrentRoomCleared();

	TMap<int32, int32> RowCounts;
	for (const FWHFloorMapNodeStruct& Node : Nodes)
	{
		++RowCounts.FindOrAdd(Node.Row);
	}

	// §5 상태 계산
	auto IsAvailable = [&](int32 NodeId)
	{
		return bCleared && Edges.ContainsByPredicate([&](const FWHFloorMapEdgeStruct& Edge) { return Edge.From == Current && Edge.To == NodeId; });
	};
	NodeStates.SetNum(Nodes.Num());
	TArray<FVector2D> Centers;
	TArray<float> Diameters;
	for (int32 NodeId = 0; NodeId < Nodes.Num(); ++NodeId)
	{
		const FWHFloorMapNodeStruct& Node = Nodes[NodeId];
		NodeStates[NodeId] = NodeId == Current ? ENodeState::Current
			: Path.Contains(NodeId) ? ENodeState::Visited
			: IsAvailable(NodeId) ? ENodeState::Available
			: Node.Row > CurrentRow ? ENodeState::Locked
			: ENodeState::Skipped;
		Centers.Add(GetNodeCenter(Node.Row, Node.Column, RowCounts.FindRef(Node.Row)));
		Diameters.Add(GetRoomDisplay(NodeId).bLargeNode ? Map.LargeNodeSize : Map.SmallNodeSize);
	}

	// 선을 먼저 (노드가 위)
	for (const FWHFloorMapEdgeStruct& Edge : Edges)
	{
		if (!Nodes.IsValidIndex(Edge.From) || !Nodes.IsValidIndex(Edge.To))
		{
			continue;
		}
		const int32 TraveledIndex = Path.IndexOfByKey(Edge.From);
		const ELineState State = Path.IsValidIndex(TraveledIndex + 1) && TraveledIndex != INDEX_NONE && Path[TraveledIndex + 1] == Edge.To ? ELineState::Traveled
			: bCleared && Edge.From == Current ? ELineState::Available
			: Nodes[Edge.From].Row > CurrentRow || Edge.From == Current ? ELineState::Locked
			: ELineState::Broken;
		const FWHFloorMapLineStyleStruct& Style = State == ELineState::Traveled ? Map.TraveledLine
			: State == ELineState::Available ? Map.AvailableLine
			: State == ELineState::Locked ? Map.LockedLine
			: Map.BrokenLine;

		const FVector2D From = Centers[Edge.From];
		const FVector2D To = Centers[Edge.To];
		const FVector2D Delta = To - From;
		const float Distance = Delta.Size();
		const float Length = Distance - Diameters[Edge.From] * 0.5f - Diameters[Edge.To] * 0.5f - Map.LineGap * 2.f;
		if (Length <= 0.f)
		{
			continue;
		}
		const FVector2D Direction = Delta / Distance;
		const FVector2D Start = From + Direction * (Diameters[Edge.From] * 0.5f + Map.LineGap);
		const FVector2D QuadSize(Length, Style.Thickness + Map.LineGlowPadding * 2.f);

		UMaterialInstanceDynamic* Material = MakeMaterial(LineMaterial, this);
		if (Material)
		{
			Material->SetScalarParameterValue(TEXT("LengthPx"), QuadSize.X);
			Material->SetScalarParameterValue(TEXT("QuadHeight"), QuadSize.Y);
			Material->SetScalarParameterValue(TEXT("Thickness"), Style.Thickness);
			Material->SetVectorParameterValue(TEXT("Color"), Style.Color);
			Material->SetScalarParameterValue(TEXT("Opacity"), Style.Opacity);
			Material->SetVectorParameterValue(TEXT("GlowColor"), Style.GlowColor);
			Material->SetScalarParameterValue(TEXT("GlowBlur"), Style.GlowBlur);
			Material->SetScalarParameterValue(TEXT("Dashed"), Style.bDashed ? 1.f : 0.f);
			Material->SetScalarParameterValue(TEXT("DashLength"), Style.DashLength);
			Material->SetScalarParameterValue(TEXT("GapLength"), Style.GapLength);
			Material->SetScalarParameterValue(TEXT("GapAlpha"), Style.GapAlpha);
			Material->SetScalarParameterValue(TEXT("DashCycleSeconds"), Style.DashCycleSeconds);
		}
		UImage* Line = MakeImage(WidgetTree, Material, QuadSize);
		// 이미지 가로(UV.x)가 아래 방 → 위 방 방향이 되게 돌린다 (점선이 진행 방향으로 흐른다)
		Line->SetRenderTransformAngle(FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X)));
		PlaceCentered(GraphCanvas, Line, Start + Direction * (Length * 0.5f), QuadSize);
	}

	for (int32 NodeId = 0; NodeId < Nodes.Num(); ++NodeId)
	{
		const FWHFloorMapNodeStyleStruct& Style = GetNodeStyle(NodeStates[NodeId]);
		const FWHFloorMapRoomDisplayStruct& Display = GetRoomDisplay(NodeId);
		const float Diameter = Diameters[NodeId];
		const FVector2D Center = Centers[NodeId];

		const FVector2D NodeQuad(Diameter + Map.NodeGlowPadding * 2.f);
		UImage* NodeImage = MakeImage(WidgetTree, MakeNodeMaterial(Style, Diameter, Map.NodeGlowPadding, 1.f), NodeQuad);
		PlaceCentered(GraphCanvas, NodeImage, Center, NodeQuad);

		if (!Display.Icon.IsNull())
		{
			const FName IconKey(Display.Icon.ToSoftObjectPath().ToString());
			TObjectPtr<UTexture2D>& Icon = LoadedIcons.FindOrAdd(IconKey);
			if (!Icon)
			{
				Icon = Display.Icon.LoadSynchronous();
			}
			UImage* IconImage = WidgetTree->ConstructWidget<UImage>();
			IconImage->SetBrushFromTexture(Icon);
			IconImage->SetColorAndOpacity(Style.IconColor.CopyWithNewOpacity(Style.IconColor.A * Style.Opacity));
			IconImage->SetVisibility(ESlateVisibility::HitTestInvisible);
			const FVector2D IconSize(Diameter * Map.IconScale);
			PlaceCentered(GraphCanvas, IconImage, Center, IconSize);
		}

		// 지나온 방에만 (지금 방은 깨도 안 찍는다). 클리어해야 다음 방으로 넘어가니 지나온 방 = 깬 방. 싸워서 깨는 종류만 (설정 ClearedMarkRoomTypes)
		if (NodeStates[NodeId] == ENodeState::Visited && !Nodes[NodeId].bUnknown && Map.ClearedMarkRoomTypes.Contains(Nodes[NodeId].RoomType) && !Map.ClearedMark.IsNull())
		{
			if (!LoadedClearedMark)
			{
				LoadedClearedMark = Map.ClearedMark.LoadSynchronous();
			}
			UImage* MarkImage = WidgetTree->ConstructWidget<UImage>();
			MarkImage->SetBrushFromTexture(LoadedClearedMark);
			MarkImage->SetVisibility(ESlateVisibility::HitTestInvisible);
			PlaceCentered(GraphCanvas, MarkImage, Center, FVector2D(Diameter));
		}

		if (Style.bMarker)
		{
			UMaterialInstanceDynamic* Marker = MakeMaterial(MarkerMaterial, this);
			if (Marker)
			{
				Marker->SetVectorParameterValue(TEXT("Color"), Map.MarkerColor);
			}
			const FVector2D MarkerCenter(Center.X - Diameter * 0.5f - Map.MarkerGap + Map.MarkerSize.X * 0.5f, Center.Y);
			PlaceCentered(GraphCanvas, MakeImage(WidgetTree, Marker, Map.MarkerSize), MarkerCenter, Map.MarkerSize);
		}

		SetAccessibleName(NodeImage, FText::Format(LOCTEXT("NodeAccessible", "{0}, {1}"), Display.Name, Style.Label));
		NodeHits.Add({ Center, Diameter * 0.5f, NodeId });
	}

	// 툴팁은 맨 위
	if (UCanvasPanelSlot* TooltipSlot = GraphCanvas->AddChildToCanvas(Tooltip))
	{
		TooltipSlot->SetAutoSize(true);
	}
	Tooltip->SetVisibility(ESlateVisibility::Collapsed);
	HoveredNodeId = INDEX_NONE;
}

void UWHFloorMapWidget::HandleMapUpdated(FGameplayTag Channel, const FWHFloorMapUpdatedMessageStruct& Message)
{
	RebuildGraph();
}

FReply UWHFloorMapWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (GraphCanvas)
	{
		const FVector2D Local = GraphCanvas->GetCachedGeometry().AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition());
		const FNodeHit* Hit = NodeHits.FindByPredicate([&Local](const FNodeHit& Candidate)
		{
			return FVector2D::DistSquared(Local, Candidate.Center) <= FMath::Square(Candidate.Radius);
		});
		if (!Hit)
		{
			HideTooltip();
		}
		else if (Hit->NodeId != HoveredNodeId)
		{
			ShowTooltip(Hit->NodeId);
		}
	}
	return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
}

void UWHFloorMapWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	HideTooltip();
	Super::NativeOnMouseLeave(InMouseEvent);
}

void UWHFloorMapWidget::ShowTooltip(int32 NodeId)
{
	const FNodeHit* Hit = NodeHits.FindByPredicate([NodeId](const FNodeHit& Candidate) { return Candidate.NodeId == NodeId; });
	if (!Hit || !Tooltip)
	{
		return;
	}
	const FWHFloorMapSettingsStruct& Map = FloorMapSettings();
	const FWHFloorMapRoomDisplayStruct& Display = GetRoomDisplay(NodeId);
	TooltipName->SetText(Display.Name);
	TooltipDescription->SetText(Display.Description);

	// 노드 오른쪽에 띄우고, 창 밖으로 나가면 왼쪽
	const float GraphLeftInWindow = (Map.WindowSize.X - Map.GraphSize.X) * 0.5f;
	float X = Hit->Center.X + Hit->Radius + Map.TooltipOffset.X;
	if (GraphLeftInWindow + X + Map.TooltipWidth > Map.WindowSize.X)
	{
		X = Hit->Center.X - Hit->Radius - Map.TooltipOffset.X - Map.TooltipWidth;
	}
	if (UCanvasPanelSlot* TooltipSlot = Cast<UCanvasPanelSlot>(Tooltip->Slot))
	{
		TooltipSlot->SetPosition(FVector2D(X, Hit->Center.Y - Map.TooltipOffset.Y));
	}
	Tooltip->SetVisibility(ESlateVisibility::HitTestInvisible);
	HoveredNodeId = NodeId;
}

void UWHFloorMapWidget::HideTooltip()
{
	if (Tooltip && HoveredNodeId != INDEX_NONE)
	{
		Tooltip->SetVisibility(ESlateVisibility::Collapsed);
	}
	HoveredNodeId = INDEX_NONE;
}

FText UWHFloorMapWidget::GetToggleKeyText() const
{
	const UEnhancedInputLocalPlayerSubsystem* InputSubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetOwningLocalPlayer());
	const UInputAction* Action = FloorMapSettings().ToggleAction.LoadSynchronous();
	const TArray<FKey> Keys = InputSubsystem && Action ? InputSubsystem->QueryKeysMappedToAction(Action) : TArray<FKey>();
	if (Keys.IsEmpty())
	{
		return FText::GetEmpty();
	}
	const FText* Custom = GetDefault<UWHUISettings>()->SettingsScreen.KeyDisplayNames.Find(Keys[0]);
	return Custom ? *Custom : Keys[0].GetDisplayName(false);
}

FReply UWHFloorMapWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		Close();
		return FReply::Handled();
	}

	// 지도가 떠 있으면 게임 입력이 막혀 여닫기 입력이 안 오니 같은 키를 여기서 받아 닫는다
	const UEnhancedInputLocalPlayerSubsystem* InputSubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetOwningLocalPlayer());
	const UInputAction* Action = FloorMapSettings().ToggleAction.LoadSynchronous();
	if (!InKeyEvent.IsRepeat() && InputSubsystem && Action && InputSubsystem->QueryKeysMappedToAction(Action).Contains(InKeyEvent.GetKey()))
	{
		Close();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UWHFloorMapWidget::Close()
{
	if (UWHUIManagerSubsystem* UIManager = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<UWHUIManagerSubsystem>() : nullptr)
	{
		UIManager->PopWidget(this);
	}
	else
	{
		RemoveFromParent();
	}
}

#undef LOCTEXT_NAMESPACE
