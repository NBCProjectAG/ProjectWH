#include "WHWindowWidget.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "Misc/ConfigCacheIni.h"
#include "WH/Core/WHPlayerController.h"
#include "WH/UI/Core/WHUIManagerSubsystem.h"
#include "WH/UI/Core/WHUISound.h"

namespace
{
	const TCHAR* PositionConfigKey = TEXT("PanelOffset");

	/** 열려 있는 창 (아래 → 위 순서) */
	TArray<TWeakObjectPtr<UWHWindowWidget>> OpenWindows;
}

UWHWindowWidget::UWHWindowWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
	// 창 밖 클릭도 받아야 포커스를 지킨다
	SetVisibility(ESlateVisibility::Visible);
}

void UWHWindowWidget::ToggleWindow(APlayerController* PC, TSubclassOf<UWHWindowWidget> WindowClass)
{
	if (!PC || !PC->IsLocalController() || !WindowClass)
	{
		return;
	}
	UWHUIManagerSubsystem* UIManager = ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(PC->GetLocalPlayer());
	if (!UIManager)
	{
		return;
	}

	TArray<UUserWidget*> Open;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(PC, Open, WindowClass, true);
	if (Open.Num() > 0)
	{
		for (UUserWidget* Widget : Open)
		{
			UIManager->PopWidget(Widget);
		}
		return;
	}
	UIManager->PushWidget(EWHUILayerType::Menu, WindowClass, /*bBlockGameInput*/ true);
}

void UWHWindowWidget::InitWindow(UBorder* InPanel, UWidget* InDragHandle, FVector2D Anchor, FVector2D DefaultOffset, const FString& InPositionConfigSection)
{
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;

	Panel = InPanel;
	DragHandle = InDragHandle;
	PanelAnchor = Anchor;
	PanelOffset = DefaultOffset;
	PositionConfigSection = InPositionConfigSection;

	if (UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(Panel))
	{
		PanelSlot->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
		PanelSlot->SetAlignment(Anchor);
		PanelSlot->SetAutoSize(true);
		PanelSlot->SetPosition(PanelOffset);
	}
}

UButton* UWHWindowWidget::MakeCloseButton(UWidget* Content, const FLinearColor& AccentColor)
{
	UButton* CloseButton = WidgetTree->ConstructWidget<UButton>();
	FButtonStyle CloseStyle;
	CloseStyle.SetNormal(FSlateNoResource());
	CloseStyle.SetHovered(FSlateRoundedBoxBrush(AccentColor.CopyWithNewOpacity(0.2f), 2.f));
	CloseStyle.SetPressed(FSlateRoundedBoxBrush(AccentColor.CopyWithNewOpacity(0.35f), 2.f));
	CloseStyle.SetDisabled(FSlateNoResource());
	CloseStyle.SetNormalPadding(FMargin(8.f, 2.f));
	CloseStyle.SetPressedPadding(FMargin(8.f, 2.f));
	CloseButton->SetStyle(CloseStyle);
	WHUISound::ApplyClickSound(CloseButton);
	CloseButton->SetContent(Content);
	CloseButton->OnClicked.AddDynamic(this, &ThisClass::Close);
	return CloseButton;
}

void UWHWindowWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetKeyboardFocus();

	// 지난번에 옮겨 둔 자리에서 연다 (화면 안 맞춤은 크기가 잡힌 뒤 Tick에서)
	if (!PositionConfigSection.IsEmpty())
	{
		GConfig->GetVector2D(*PositionConfigSection, PositionConfigKey, PanelOffset, GGameUserSettingsIni);
	}
	SetPanelOffset(PanelOffset);

	OpenWindows.Add(this);
	RefreshScreenCatcher();
}

void UWHWindowWidget::NativeDestruct()
{
	OpenWindows.Remove(this);
	RefreshScreenCatcher();
	Super::NativeDestruct();
}

void UWHWindowWidget::RefreshScreenCatcher() const
{
	// 화면 전체로 클릭을 받는 건 맨 아래 창 하나만: 위 창까지 화면을 덮으면 아래 창을 누를 수 없다
	OpenWindows.RemoveAll([](const TWeakObjectPtr<UWHWindowWidget>& Window) { return !Window.IsValid(); });
	bool bFirst = true;
	for (const TWeakObjectPtr<UWHWindowWidget>& Window : OpenWindows)
	{
		if (Window->GetOwningLocalPlayer() != GetOwningLocalPlayer())
		{
			continue;
		}
		const ESlateVisibility Catch = bFirst ? ESlateVisibility::Visible : ESlateVisibility::SelfHitTestInvisible;
		Window->SetVisibility(Catch);
		if (UWidget* Root = Window->WidgetTree ? Window->WidgetTree->RootWidget : nullptr)
		{
			Root->SetVisibility(Catch);
		}
		bFirst = false;
	}
}

void UWHWindowWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// 해상도가 바뀌어도 창이 화면 밖으로 나가지 않게
	if (!bDraggingPanel)
	{
		SetPanelOffset(PanelOffset);
	}
}

void UWHWindowWidget::SetPanelOffset(FVector2D Offset)
{
	UCanvasPanelSlot* PanelSlot = Panel ? Cast<UCanvasPanelSlot>(Panel->Slot) : nullptr;
	if (!PanelSlot)
	{
		return;
	}

	// 창 왼쪽 위 = 기준점×화면 + Offset - 기준점×창. 이게 [0, 화면-창] 안이 되도록:
	// Offset은 [-기준점×남는 공간, (1-기준점)×남는 공간]
	const FVector2D ScreenSize = GetCachedGeometry().GetLocalSize();
	const FVector2D PanelSize = Panel->GetDesiredSize();
	if (ScreenSize.X > 0.f && ScreenSize.Y > 0.f)
	{
		const FVector2D Space(FMath::Max(0.f, ScreenSize.X - PanelSize.X), FMath::Max(0.f, ScreenSize.Y - PanelSize.Y));
		Offset.X = FMath::Clamp(Offset.X, -PanelAnchor.X * Space.X, (1.f - PanelAnchor.X) * Space.X);
		Offset.Y = FMath::Clamp(Offset.Y, -PanelAnchor.Y * Space.Y, (1.f - PanelAnchor.Y) * Space.Y);
	}

	PanelOffset = Offset;
	if (!PanelSlot->GetPosition().Equals(Offset))
	{
		PanelSlot->SetPosition(Offset);
	}
}

FReply UWHWindowWidget::NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// 창 안(버튼 위 포함)을 누르면 이 창을 맨 위로. 누른 입력은 그대로 아래로 흘려보낸다
	if (Panel && Panel->GetCachedGeometry().IsUnderLocation(InMouseEvent.GetScreenSpacePosition())
		&& OpenWindows.Num() > 1 && OpenWindows.Last().Get() != this)
	{
		OpenWindows.Remove(this);
		OpenWindows.Add(this);
		RefreshScreenCatcher();
		if (UWHUIManagerSubsystem* UIManager = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<UWHUIManagerSubsystem>() : nullptr)
		{
			UIManager->BringToFront(this);
		}
	}
	return Super::NativeOnPreviewMouseButtonDown(InGeometry, InMouseEvent);
}

FReply UWHWindowWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const FVector2D ScreenPos = InMouseEvent.GetScreenSpacePosition();
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && Panel && DragHandle
		&& Panel->GetCachedGeometry().IsUnderLocation(ScreenPos))
	{
		// 창 위쪽 여백 + 제목줄을 잡으면 옮기기 시작
		const FGeometry& HandleGeometry = DragHandle->GetCachedGeometry();
		if (ScreenPos.Y <= HandleGeometry.LocalToAbsolute(HandleGeometry.GetLocalSize()).Y)
		{
			bDraggingPanel = true;
			DragGrabOffset = InGeometry.AbsoluteToLocal(ScreenPos) - PanelOffset;
			return FReply::Handled().CaptureMouse(TakeWidget()).SetUserFocus(TakeWidget(), EFocusCause::Mouse);
		}
	}

	// 창 안 빈 곳이나 창 밖(게임 화면)을 눌러도 포커스는 창에 남긴다
	return FReply::Handled().SetUserFocus(TakeWidget(), EFocusCause::Mouse);
}

FReply UWHWindowWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bDraggingPanel)
	{
		SetPanelOffset(InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition()) - DragGrabOffset);
		return FReply::Handled();
	}
	return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
}

FReply UWHWindowWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (bDraggingPanel && InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		bDraggingPanel = false;
		if (!PositionConfigSection.IsEmpty())
		{
			GConfig->SetVector2D(*PositionConfigSection, PositionConfigKey, PanelOffset, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
		return FReply::Handled().ReleaseMouseCapture();
	}
	return Super::NativeOnMouseButtonUp(InGeometry, InMouseEvent);
}

FReply UWHWindowWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		Close();
		return FReply::Handled();
	}

	const UEnhancedInputLocalPlayerSubsystem* InputSubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetOwningLocalPlayer());
	const UInputAction* Action = GetToggleAction();
	if (!InKeyEvent.IsRepeat() && InputSubsystem && Action && InputSubsystem->QueryKeysMappedToAction(Action).Contains(InKeyEvent.GetKey()))
	{
		Close();
		return FReply::Handled();
	}

	// 다른 창의 여닫기 키 (I 창이 떠 있을 때 U 등)
	if (AWHPlayerController* WHPC = Cast<AWHPlayerController>(GetOwningPlayer()); !InKeyEvent.IsRepeat() && WHPC && WHPC->ToggleWindowByKey(InKeyEvent.GetKey()))
	{
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UWHWindowWidget::Close()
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
