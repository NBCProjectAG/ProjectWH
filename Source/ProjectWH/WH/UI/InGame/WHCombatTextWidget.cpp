#include "WHCombatTextWidget.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "Styling/CoreStyle.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/UI/Core/WHUISettings.h"

namespace
{
	const FWHCombatTextSettingsStruct& TextSettings()
	{
		return GetDefault<UWHUISettings>()->CombatText;
	}

	const FLinearColor& ColorFor(EWHCombatTextType Type)
	{
		const FWHCombatTextSettingsStruct& Style = TextSettings();
		switch (Type)
		{
		case EWHCombatTextType::CriticalDealt: return Style.CriticalDealtColor;
		case EWHCombatTextType::DamageTaken: return Style.DamageTakenColor;
		case EWHCombatTextType::Heal: return Style.HealColor;
		default: return Style.DamageDealtColor;
		}
	}
}

void UWHCombatTextWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("CombatTextCanvas"));
	WidgetTree->RootWidget = Canvas;
	SetVisibility(ESlateVisibility::HitTestInvisible);

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		Listener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			WHMessageTags::Combat_TextShown, this, &ThisClass::HandleCombatText);
	}
}

void UWHCombatTextWidget::NativeDestruct()
{
	Listener.Unregister();
	Super::NativeDestruct();
}

void UWHCombatTextWidget::HandleCombatText(FGameplayTag Channel, const FWHCombatTextMessageStruct& Message)
{
	const FWHCombatTextSettingsStruct& Style = TextSettings();
	if (Entries.Num() >= Style.MaxCount)
	{
		Release(0);
	}

	UTextBlock* Text = FreeTexts.Num() > 0 ? FreeTexts.Pop() : nullptr;
	if (!Text)
	{
		Text = WidgetTree->ConstructWidget<UTextBlock>();
		UCanvasPanelSlot* CanvasSlot = Canvas->AddChildToCanvas(Text);
		CanvasSlot->SetAutoSize(true);
		CanvasSlot->SetAlignment(FVector2D(0.5f, 1.0f));
		Text->SetRenderTransformPivot(FVector2D(0.5f, 1.0f));
	}

	const bool bCritical = Message.Type == EWHCombatTextType::CriticalDealt;
	const int32 Size = bCritical ? Style.CriticalFontSize : Style.FontSize;
	FSlateFontInfo Font = Style.Font.HasValidFont() ? Style.Font : FCoreStyle::GetDefaultFontStyle("Bold", Size);
	Font.Size = Size;
	Font.OutlineSettings.OutlineSize = Style.OutlineSize;
	Font.OutlineSettings.OutlineColor = Style.OutlineColor;
	Text->SetFont(Font);
	Text->SetColorAndOpacity(FSlateColor(ColorFor(Message.Type)));

	const FText Number = FText::AsNumber(Message.Amount);
	Text->SetText(Message.Type == EWHCombatTextType::Heal
		? FText::FromString(Style.HealPrefix + Number.ToString())
		: Number);
	Text->SetRenderOpacity(1.0f);
	Text->SetRenderScale(FVector2D::UnitVector);
	Text->SetVisibility(ESlateVisibility::Collapsed);

	FWHCombatTextEntryStruct& Entry = Entries.AddDefaulted_GetRef();
	Entry.Text = Text;
	Entry.WorldLocation = Message.Location + FVector(0.0f, 0.0f, Style.HeadOffset);
	Entry.ScreenOffset = FVector2D(
		FMath::FRandRange(-Style.RandomOffset.X, Style.RandomOffset.X),
		FMath::FRandRange(-Style.RandomOffset.Y, Style.RandomOffset.Y));
	Entry.StartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	Entry.bCritical = bCritical;
}

void UWHCombatTextWidget::Release(int32 Index)
{
	if (!Entries.IsValidIndex(Index))
	{
		return;
	}
	Entries[Index].Text->SetVisibility(ESlateVisibility::Collapsed);
	FreeTexts.Add(Entries[Index].Text);
	Entries.RemoveAt(Index);
}

void UWHCombatTextWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	APlayerController* PC = GetOwningPlayer();
	UWorld* World = GetWorld();
	if (!PC || !PC->PlayerCameraManager || !World || Entries.Num() == 0)
	{
		return;
	}

	const FWHCombatTextSettingsStruct& Style = TextSettings();
	const double Now = World->GetTimeSeconds();
	const FVector CameraLocation = PC->PlayerCameraManager->GetCameraLocation();

	for (int32 Index = Entries.Num() - 1; Index >= 0; --Index)
	{
		FWHCombatTextEntryStruct& Entry = Entries[Index];
		const float Elapsed = static_cast<float>(Now - Entry.StartTime);
		const float Alpha = Elapsed / Style.Lifetime;
		if (Alpha >= 1.0f)
		{
			Release(Index);
			continue;
		}

		FVector2D ScreenPosition = FVector2D::ZeroVector;
		const bool bShow = FVector::DistSquared(CameraLocation, Entry.WorldLocation) < FMath::Square(Style.MaxDrawDistance)
			&& UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, Entry.WorldLocation, ScreenPosition, false);
		Entry.Text->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (!bShow)
		{
			continue;
		}

		// 처음엔 빠르게, 끝으로 갈수록 천천히 떠오른다
		const float Rise = Style.RiseDistance * FMath::InterpEaseOut(0.0f, 1.0f, Alpha, Style.RiseEaseExponent);
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Entry.Text->Slot))
		{
			CanvasSlot->SetPosition(ScreenPosition + Entry.ScreenOffset - FVector2D(0.0f, Rise));
		}

		const float FadeAlpha = Style.FadeStartFraction < 1.0f
			? FMath::Clamp((Alpha - Style.FadeStartFraction) / (1.0f - Style.FadeStartFraction), 0.0f, 1.0f)
			: 0.0f;
		Entry.Text->SetRenderOpacity(1.0f - FadeAlpha);

		if (Entry.bCritical)
		{
			const float PopAlpha = Style.PopTime > 0.0f ? FMath::Clamp(Elapsed / Style.PopTime, 0.0f, 1.0f) : 1.0f;
			const float Scale = FMath::Lerp(Style.CriticalPopScale, 1.0f, PopAlpha);
			Entry.Text->SetRenderScale(FVector2D(Scale, Scale));
		}
	}
}
