#include "WHStatusEffectRowWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "WH/UI/Core/WHUISettings.h"

namespace
{
	const FWHStatusIconSettingsStruct& IconSettings()
	{
		return GetDefault<UWHUISettings>()->StatusIcons;
	}
}

void UWHStatusEffectRowWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	Box = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("StatusIconBox"));
	WidgetTree->RootWidget = Box;
	SetVisibility(ESlateVisibility::HitTestInvisible);
	Refresh();
}

void UWHStatusEffectRowWidget::SetEffects(const TArray<FWHStatusEffectStruct>& InEffects)
{
	Effects = InEffects;
	Refresh();
}

UWHStatusEffectRowWidget::FWHStatusIconSlotStruct UWHStatusEffectRowWidget::MakeIconSlot()
{
	const FWHStatusIconSettingsStruct& Style = IconSettings();
	FWHStatusIconSlotStruct IconSlot;

	USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
	Size->SetWidthOverride(Style.IconSize);
	Size->SetHeightOverride(Style.IconSize);

	// 테두리 색 Border 안에 어두운 바탕 Border를 한 겹 더 넣어 테두리만 색이 보이게 한다 (아이콘 투명 부분이 물들지 않게)
	IconSlot.Frame = WidgetTree->ConstructWidget<UBorder>();
	IconSlot.Frame->SetPadding(FMargin(Style.FrameThickness));
	UBorder* Background = WidgetTree->ConstructWidget<UBorder>();
	Background->SetBrushColor(Style.BackgroundColor);
	Background->SetPadding(FMargin(0.0f));

	UOverlay* Overlay = WidgetTree->ConstructWidget<UOverlay>();
	IconSlot.Icon = WidgetTree->ConstructWidget<UImage>();
	IconSlot.Timer = WidgetTree->ConstructWidget<UImage>();
	if (UMaterialInterface* TimerMaterial = Style.TimerMaterial.LoadSynchronous())
	{
		IconSlot.Timer->SetBrushFromMaterial(TimerMaterial);
		IconSlot.TimerMaterial = IconSlot.Timer->GetDynamicMaterial();
	}
	for (UImage* Image : { IconSlot.Icon, IconSlot.Timer })
	{
		UOverlaySlot* OverlaySlot = Overlay->AddChildToOverlay(Image);
		OverlaySlot->SetHorizontalAlignment(HAlign_Fill);
		OverlaySlot->SetVerticalAlignment(VAlign_Fill);
	}

	Background->SetContent(Overlay);
	IconSlot.Frame->SetContent(Background);

	// 스택 수는 아이콘 오른쪽 아래 모서리에 작게
	UOverlay* SlotOverlay = WidgetTree->ConstructWidget<UOverlay>();
	UOverlaySlot* FrameSlot = SlotOverlay->AddChildToOverlay(IconSlot.Frame);
	FrameSlot->SetHorizontalAlignment(HAlign_Fill);
	FrameSlot->SetVerticalAlignment(VAlign_Fill);

	IconSlot.Count = WidgetTree->ConstructWidget<UTextBlock>();
	FSlateFontInfo Font = IconSlot.Count->GetFont();
	if (const UFont* CountFont = Style.CountFont.LoadSynchronous())
	{
		Font.FontObject = CountFont;
	}
	Font.Size = Style.CountFontSize;
	Font.TypefaceFontName = TEXT("Bold");
	Font.OutlineSettings.OutlineSize = Style.CountOutlineSize;
	IconSlot.Count->SetFont(Font);
	UOverlaySlot* CountSlot = SlotOverlay->AddChildToOverlay(IconSlot.Count);
	CountSlot->SetHorizontalAlignment(HAlign_Right);
	CountSlot->SetVerticalAlignment(VAlign_Bottom);
	CountSlot->SetPadding(Style.CountOffset);

	Size->AddChild(SlotOverlay);

	UHorizontalBoxSlot* BoxSlot = Box->AddChildToHorizontalBox(Size);
	BoxSlot->SetPadding(FMargin(0.0f, 0.0f, Style.Spacing, 0.0f));
	IconSlot.Root = Size;
	return IconSlot;
}

void UWHStatusEffectRowWidget::Refresh()
{
	if (!Box)
	{
		return;
	}

	const FWHStatusIconSettingsStruct& Style = IconSettings();
	const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	const double ServerNow = GameState ? GameState->GetServerWorldTimeSeconds() : 0.0;
	// UI 머티리얼의 Time 노드와 같은 시계
	const double MaterialNow = FApp::GetCurrentTime() - GStartTime;

	while (IconSlots.Num() < Effects.Num())
	{
		IconSlots.Add(MakeIconSlot());
	}

	for (int32 i = 0; i < IconSlots.Num(); ++i)
	{
		FWHStatusIconSlotStruct& IconSlot = IconSlots[i];
		if (!Effects.IsValidIndex(i))
		{
			IconSlot.Root->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}

		const FWHStatusEffectStruct& Effect = Effects[i];
		TObjectPtr<UTexture2D>& Icon = LoadedIcons.FindOrAdd(Effect.Icon);
		if (!Icon)
		{
			Icon = Effect.Icon.LoadSynchronous();
		}
		IconSlot.Icon->SetBrushFromTexture(Icon);
		IconSlot.Frame->SetBrushColor(Effect.Type == EWHStatusEffectType::Debuff ? Style.DebuffFrameColor : Style.BuffFrameColor);

		const bool bShowCount = Effect.StackCount > 0;
		IconSlot.Count->SetVisibility(bShowCount ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bShowCount)
		{
			IconSlot.Count->SetText(FText::AsNumber(Effect.StackCount));
		}

		const bool bTimed = Effect.Duration > 0.f && IconSlot.TimerMaterial;
		IconSlot.Timer->SetVisibility(bTimed ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (bTimed)
		{
			const double Elapsed = ServerNow - Effect.StartServerTime;
			IconSlot.TimerMaterial->SetScalarParameterValue(TEXT("StartTime"), static_cast<float>(MaterialNow - Elapsed));
			IconSlot.TimerMaterial->SetScalarParameterValue(TEXT("Duration"), Effect.Duration);
		}

		IconSlot.Root->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}
