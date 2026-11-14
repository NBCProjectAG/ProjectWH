#include "WHConfirmPromptWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Font.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Styling/CoreStyle.h"
#include "WH/UI/Core/WHUIManagerSubsystem.h"
#include "WH/UI/Core/WHUISettings.h"

namespace
{
	// 등반 확인창(UWHRunStartPromptWidget)과 같은 톤
	const FLinearColor BackgroundColor(FColor(0x0A, 0x09, 0x08, 0xF2));
	const FLinearColor DimColor(0.f, 0.f, 0.f, 0.6f);
	const FLinearColor AccentColor(FColor(0xA8, 0x90, 0x60));
	const FLinearColor TextColor(FColor(0xDA, 0xD3, 0xC5));
	const FLinearColor SubTextColor(FColor(0xB8, 0xB0, 0xA2));

	FSlateFontInfo MakeFont(int32 Size, FName Typeface)
	{
		if (const UFont* Font = GetDefault<UWHUISettings>()->RunStartPromptFont.LoadSynchronous())
		{
			return FSlateFontInfo(Font, Size, Typeface);
		}
		return FCoreStyle::GetDefaultFontStyle("Regular", Size);
	}

	UTextBlock* MakeText(UWidgetTree* Tree, int32 Size, FName Typeface, const FLinearColor& Color)
	{
		UTextBlock* Text = Tree->ConstructWidget<UTextBlock>();
		Text->SetFont(MakeFont(Size, Typeface));
		Text->SetColorAndOpacity(FSlateColor(Color));
		Text->SetJustification(ETextJustify::Center);
		return Text;
	}
}

void UWHConfirmPromptWidget::Setup(FWHConfirmPromptArgs&& InArgs)
{
	Args = MoveTemp(InArgs);
	TitleText->SetText(Args.Title);
	TitleText->SetVisibility(Args.Title.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	ConfirmLabel->SetText(Args.ConfirmLabel);
	CancelLabel->SetText(Args.CancelLabel);
	if (Args.AutoCancelSeconds > 0.0f)
	{
		if (UWorld* World = GetWorld())
		{
			AutoCancelAt = World->GetRealTimeSeconds() + Args.AutoCancelSeconds;
			World->GetTimerManager().SetTimer(CountdownTimer, FTimerDelegate::CreateUObject(this, &ThisClass::RefreshMessage), 0.25f, true);
		}
	}
	RefreshMessage();
}

void UWHConfirmPromptWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true);
	BuildLayout();
}

void UWHConfirmPromptWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (ConfirmButton)
	{
		ConfirmButton->SetKeyboardFocus();
	}
}

FReply UWHConfirmPromptWidget::NativeOnFocusReceived(const FGeometry& InGeometry, const FFocusEvent& InFocusEvent)
{
	// UI 매니저가 창 자체에 포커스를 주면 확인 버튼으로 넘긴다 (Enter로 바로 확인)
	if (ConfirmButton && ConfirmButton->GetCachedWidget().IsValid())
	{
		return FReply::Handled().SetUserFocus(ConfirmButton->GetCachedWidget().ToSharedRef(), InFocusEvent.GetCause());
	}
	return Super::NativeOnFocusReceived(InGeometry, InFocusEvent);
}

void UWHConfirmPromptWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CountdownTimer);
	}
	Super::NativeDestruct();
}

FReply UWHConfirmPromptWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		Finish(false);
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UWHConfirmPromptWidget::BuildLayout()
{
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return;
	}

	// 화면 전체를 어둡게 깔고 가운데에 창 하나
	UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>();
	WidgetTree->RootWidget = Root;

	UBorder* Dim = WidgetTree->ConstructWidget<UBorder>();
	Dim->SetBrushColor(DimColor);
	if (UOverlaySlot* DimSlot = Root->AddChildToOverlay(Dim))
	{
		DimSlot->SetHorizontalAlignment(HAlign_Fill);
		DimSlot->SetVerticalAlignment(VAlign_Fill);
	}

	USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
	Size->SetWidthOverride(560.f);
	if (UOverlaySlot* SizeSlot = Root->AddChildToOverlay(Size))
	{
		SizeSlot->SetHorizontalAlignment(HAlign_Center);
		SizeSlot->SetVerticalAlignment(VAlign_Center);
	}

	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>();
	Panel->SetBrush(FSlateRoundedBoxBrush(BackgroundColor, 0.f, AccentColor.CopyWithNewOpacity(0.4f), 1.f));
	Panel->SetPadding(FMargin(48.f, 40.f));
	Size->SetContent(Panel);

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Panel->SetContent(Column);

	TitleText = MakeText(WidgetTree, 13, TEXT("Light"), AccentColor);
	if (UVerticalBoxSlot* TitleSlot = Column->AddChildToVerticalBox(TitleText))
	{
		TitleSlot->SetHorizontalAlignment(HAlign_Fill);
		TitleSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
	}

	MessageText = MakeText(WidgetTree, 20, TEXT("Light"), TextColor);
	MessageText->SetAutoWrapText(true);
	if (UVerticalBoxSlot* MessageSlot = Column->AddChildToVerticalBox(MessageText))
	{
		MessageSlot->SetHorizontalAlignment(HAlign_Fill);
	}

	UHorizontalBox* Buttons = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (UVerticalBoxSlot* ButtonsSlot = Column->AddChildToVerticalBox(Buttons))
	{
		ButtonsSlot->SetHorizontalAlignment(HAlign_Center);
		ButtonsSlot->SetPadding(FMargin(0.f, 36.f, 0.f, 0.f));
	}

	// 왼쪽이 물러서기(취소), 오른쪽이 진행(확인)
	CancelButton = MakeButton(CancelLabel, false);
	ConfirmButton = MakeButton(ConfirmLabel, true);
	for (UButton* Button : { CancelButton.Get(), ConfirmButton.Get() })
	{
		if (UHorizontalBoxSlot* ButtonSlot = Buttons->AddChildToHorizontalBox(Button))
		{
			ButtonSlot->SetPadding(FMargin(10.f, 0.f));
		}
	}
	CancelButton->OnClicked.AddDynamic(this, &ThisClass::HandleCancelClicked);
	ConfirmButton->OnClicked.AddDynamic(this, &ThisClass::HandleConfirmClicked);
}

UButton* UWHConfirmPromptWidget::MakeButton(TObjectPtr<UTextBlock>& OutLabel, bool bPrimary)
{
	UButton* Button = WidgetTree->ConstructWidget<UButton>();

	const FLinearColor Outline = bPrimary ? AccentColor : AccentColor.CopyWithNewOpacity(0.4f);
	FButtonStyle Style = Button->GetStyle();
	Style.SetNormal(FSlateRoundedBoxBrush(FLinearColor(FColor(0x14, 0x12, 0x10)), 0.f, Outline, 1.f));
	Style.SetHovered(FSlateRoundedBoxBrush(AccentColor.CopyWithNewOpacity(0.18f), 0.f, AccentColor, 1.f));
	Style.SetPressed(FSlateRoundedBoxBrush(AccentColor.CopyWithNewOpacity(0.32f), 0.f, AccentColor, 1.f));
	Style.SetNormalPadding(FMargin(36.f, 12.f));
	Style.SetPressedPadding(FMargin(36.f, 13.f, 36.f, 11.f));
	Button->SetStyle(Style);

	OutLabel = MakeText(WidgetTree, 16, bPrimary ? TEXT("Medium") : TEXT("Light"), bPrimary ? TextColor : SubTextColor);
	Button->SetContent(OutLabel);
	return Button;
}

void UWHConfirmPromptWidget::RefreshMessage()
{
	if (Args.AutoCancelSeconds <= 0.0f)
	{
		MessageText->SetText(Args.Message);
		return;
	}

	const UWorld* World = GetWorld();
	const double Remaining = World ? AutoCancelAt - World->GetRealTimeSeconds() : 0.0;
	if (Remaining <= 0.0)
	{
		Finish(false);
		return;
	}
	MessageText->SetText(FText::Format(Args.Message, FText::AsNumber(FMath::CeilToInt(Remaining))));
}

void UWHConfirmPromptWidget::Finish(bool bConfirmed)
{
	if (bFinished)
	{
		return;
	}
	bFinished = true;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CountdownTimer);
	}

	// 먼저 닫는다: 콜백이 다른 창을 열거나 닫아도 스택 순서가 맞게
	if (UWHUIManagerSubsystem* UIManager = ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(GetOwningLocalPlayer()))
	{
		UIManager->PopWidget(this);
	}
	else
	{
		RemoveFromParent();
	}

	const TFunction<void()> Callback = bConfirmed ? Args.OnConfirm : Args.OnCancel;
	if (Callback)
	{
		Callback();
	}
}

void UWHConfirmPromptWidget::HandleConfirmClicked()
{
	Finish(true);
}

void UWHConfirmPromptWidget::HandleCancelClicked()
{
	Finish(false);
}
