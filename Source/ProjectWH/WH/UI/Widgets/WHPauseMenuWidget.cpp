#include "WHPauseMenuWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "WH/Core/WHGameState.h"
#include "WH/Core/WHPlayerController.h"
#include "WH/Core/WHPlayerState.h"
#include "WH/Core/Session/WHSessionSubsystem.h"
#include "WH/UI/Core/WHUIManagerSubsystem.h"
#include "WH/UI/Core/WHUISettings.h"
#include "WH/UI/Core/WHUISound.h"
#include "WH/UI/ViewModels/WHRecordArchiveViewModel.h"
#include "WH/UI/ViewModels/WHSettingsViewModel.h"
#include "WH/UI/Widgets/WHConfirmPromptWidget.h"

#define LOCTEXT_NAMESPACE "WHPauseMenu"

const FWHPauseMenuSettingsStruct& UWHPauseMenuWidget::GetSettings() const
{
	return GetDefault<UWHUISettings>()->PauseMenu;
}

void UWHPauseMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true);
	BuildLayout();
}

void UWHPauseMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetPaused(true);
	if (ResumeButton)
	{
		ResumeButton->SetKeyboardFocus();
	}
}

void UWHPauseMenuWidget::NativeDestruct()
{
	// 닫히거나 레벨 이동으로 치워지면 멈춘 게임을 되돌린다
	SetPaused(false);
	Super::NativeDestruct();
}

FReply UWHPauseMenuWidget::NativeOnFocusReceived(const FGeometry& InGeometry, const FFocusEvent& InFocusEvent)
{
	// UI 매니저가 창 자체에 포커스를 주면 계속하기로 넘긴다 (Enter로 바로 계속)
	if (ResumeButton && ResumeButton->GetCachedWidget().IsValid())
	{
		return FReply::Handled().SetUserFocus(ResumeButton->GetCachedWidget().ToSharedRef(), InFocusEvent.GetCause());
	}
	return Super::NativeOnFocusReceived(InGeometry, InFocusEvent);
}

void UWHPauseMenuWidget::SetPaused(bool bPaused)
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC || bPaused == bPausedByMenu)
	{
		return;
	}
	// 이미 다른 이유로 멈춰 있으면 건드리지 않는다 (풀 때도 내가 멈춘 것만)
	if (bPaused && PC->IsPaused())
	{
		return;
	}
	bPausedByMenu = PC->SetPause(bPaused) ? bPaused : bPausedByMenu;
}

UTextBlock* UWHPauseMenuWidget::MakeText(const FSlateFontInfo& Font, const FLinearColor& Color)
{
	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>();
	Text->SetFont(Font);
	Text->SetColorAndOpacity(FSlateColor(Color));
	return Text;
}

void UWHPauseMenuWidget::BuildLayout()
{
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return;
	}
	const FWHPauseMenuSettingsStruct& Settings = GetSettings();

	// 뒤 화면을 흐리고 어둡게 깐 뒤 가운데에 메뉴 한 열
	UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>();
	WidgetTree->RootWidget = Root;

	UBackgroundBlur* Blur = WidgetTree->ConstructWidget<UBackgroundBlur>();
	Blur->SetBlurStrength(Settings.BlurStrength);
	Blur->SetPadding(FMargin(0.f));
	UBorder* Dim = WidgetTree->ConstructWidget<UBorder>();
	Dim->SetBrushColor(Settings.DimColor);
	Blur->SetContent(Dim);
	if (UOverlaySlot* BlurSlot = Root->AddChildToOverlay(Blur))
	{
		BlurSlot->SetHorizontalAlignment(HAlign_Fill);
		BlurSlot->SetVerticalAlignment(VAlign_Fill);
	}

	USizeBox* MenuSize = WidgetTree->ConstructWidget<USizeBox>();
	MenuSize->SetWidthOverride(Settings.MenuWidth);
	if (UOverlaySlot* MenuSlot = Root->AddChildToOverlay(MenuSize))
	{
		MenuSlot->SetHorizontalAlignment(HAlign_Center);
		MenuSlot->SetVerticalAlignment(VAlign_Center);
	}
	UVerticalBox* Menu = WidgetTree->ConstructWidget<UVerticalBox>();
	MenuSize->SetContent(Menu);

	LocationText = MakeText(Settings.LabelFont, Settings.AccentColor);
	if (UVerticalBoxSlot* LocationSlot = Menu->AddChildToVerticalBox(LocationText))
	{
		LocationSlot->SetHorizontalAlignment(HAlign_Center);
		LocationSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
	}

	UTextBlock* Title = MakeText(Settings.TitleFont, Settings.TextColor);
	Title->SetText(LOCTEXT("Title", "일시 정지"));
	if (UVerticalBoxSlot* TitleSlot = Menu->AddChildToVerticalBox(Title))
	{
		TitleSlot->SetHorizontalAlignment(HAlign_Center);
		TitleSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
	}

	UBorder* TitleLine = WidgetTree->ConstructWidget<UBorder>();
	TitleLine->SetBrushColor(Settings.GoldPaleColor.CopyWithNewOpacity(0.6f));
	TitleLine->SetPadding(FMargin(0.f, 0.5f));
	if (UVerticalBoxSlot* LineSlot = Menu->AddChildToVerticalBox(TitleLine))
	{
		LineSlot->SetHorizontalAlignment(HAlign_Fill);
		LineSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 36.f));
	}

	ResumeButton = AddMenuButton(Menu, LOCTEXT("Resume", "계속하기"), LOCTEXT("ResumeHint", "ESC"), true, false);
	ResumeButton->OnClicked.AddDynamic(this, &ThisClass::HandleResumeClicked);
	AddMenuButton(Menu, LOCTEXT("Settings", "설정"), FText::GetEmpty(), false, false)->OnClicked.AddDynamic(this, &ThisClass::HandleSettingsClicked);
	AddMenuButton(Menu, LOCTEXT("RecordArchive", "기록 보관소"), FText::GetEmpty(), false, false)->OnClicked.AddDynamic(this, &ThisClass::HandleRecordArchiveClicked);
	UButton* SuspendButton = AddMenuButton(Menu, LOCTEXT("Suspend", "저장하고 나가기"), LOCTEXT("SuspendHint", "허브로"), false, false);
	SuspendButton->OnClicked.AddDynamic(this, &ThisClass::HandleSuspendClicked);
	RunOnlyWidgets.Add(SuspendButton);
	UButton* AbandonButton = AddMenuButton(Menu, LOCTEXT("Abandon", "등반 포기"), FText::GetEmpty(), false, true);
	AbandonButton->OnClicked.AddDynamic(this, &ThisClass::HandleAbandonClicked);
	RunOnlyWidgets.Add(AbandonButton);
	AddMenuButton(Menu, LOCTEXT("MainMenu", "메인으로"), FText::GetEmpty(), false, false)->OnClicked.AddDynamic(this, &ThisClass::HandleMainMenuClicked);
	AddMenuButton(Menu, LOCTEXT("Quit", "게임 종료"), FText::GetEmpty(), false, false)->OnClicked.AddDynamic(this, &ThisClass::HandleQuitClicked);
}

UButton* UWHPauseMenuWidget::AddMenuButton(UVerticalBox* Column, const FText& Label, const FText& Hint, bool bPrimary, bool bDanger)
{
	const FWHPauseMenuSettingsStruct& Settings = GetSettings();
	UButton* Button = WidgetTree->ConstructWidget<UButton>();

	// 확인창 버튼과 같은 상태: 기본 40% 테두리(기본 버튼 100%) → 호버 18% 채움 → 누름 32%. 포기는 빨강으로
	const FLinearColor Accent = bDanger ? Settings.DangerColor : Settings.AccentColor;
	const FLinearColor Outline = bPrimary ? Settings.AccentColor : Settings.AccentColor.CopyWithNewOpacity(0.4f);
	FButtonStyle Style = Button->GetStyle();
	Style.SetNormal(FSlateRoundedBoxBrush(Settings.ButtonColor, 0.f, Outline, 1.f));
	Style.SetHovered(FSlateRoundedBoxBrush(Accent.CopyWithNewOpacity(0.18f), 0.f, Accent, 1.f));
	Style.SetPressed(FSlateRoundedBoxBrush(Accent.CopyWithNewOpacity(0.32f), 0.f, Accent, 1.f));
	const FMargin& Pad = Settings.ButtonPadding;
	Style.SetNormalPadding(Pad);
	Style.SetPressedPadding(FMargin(Pad.Left, Pad.Top + 1.f, Pad.Right, Pad.Bottom - 1.f));
	Button->SetStyle(Style);
	WHUISound::ApplyClickSound(Button);

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTextBlock* LabelText = MakeText(bPrimary ? Settings.PrimaryButtonFont : Settings.ButtonFont,
		bPrimary ? Settings.ButtonTextColor : Settings.ButtonSubTextColor);
	LabelText->SetText(Label);
	if (UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(LabelText))
	{
		LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		LabelSlot->SetVerticalAlignment(VAlign_Center);
	}
	if (!Hint.IsEmpty())
	{
		UTextBlock* HintText = MakeText(Settings.ButtonHintFont, bPrimary ? Settings.AccentColor : Settings.TextSubColor);
		HintText->SetText(Hint);
		if (UHorizontalBoxSlot* HintSlot = Row->AddChildToHorizontalBox(HintText))
		{
			HintSlot->SetVerticalAlignment(VAlign_Center);
		}
	}
	// 글자는 왼쪽, 안내는 오른쪽 끝 (버튼 칸을 가로로 채운다)
	if (UButtonSlot* RowSlot = Cast<UButtonSlot>(Button->SetContent(Row)))
	{
		RowSlot->SetHorizontalAlignment(HAlign_Fill);
		RowSlot->SetVerticalAlignment(VAlign_Center);
	}

	if (UVerticalBoxSlot* ButtonSlot = Column->AddChildToVerticalBox(Button))
	{
		ButtonSlot->SetHorizontalAlignment(HAlign_Fill);
		ButtonSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
	}
	return Button;
}

void UWHPauseMenuWidget::Setup(const FText& InRegionName)
{
	RegionName = InRegionName;
	RefreshRun();
}

void UWHPauseMenuWidget::RefreshRun()
{
	const APlayerController* PC = GetOwningPlayer();
	const AWHGameState* GS = PC && PC->GetWorld() ? PC->GetWorld()->GetGameState<AWHGameState>() : nullptr;
	const AWHPlayerState* PS = PC ? PC->GetPlayerState<AWHPlayerState>() : nullptr;

	// 런 밖(허브·튜토리얼)은 층이 0
	const int32 Floor = GS ? GS->GetCurrentFloor() : 0;
	bInRun = Floor > 0 && PS;
	for (UWidget* Widget : RunOnlyWidgets)
	{
		Widget->SetVisibility(bInRun ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	LocationText->SetVisibility(bInRun ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (!bInRun)
	{
		return;
	}

	LocationText->SetText(RegionName.IsEmpty()
		? FText::Format(LOCTEXT("FloorOnly", "{0}층"), Floor)
		: FText::Format(LOCTEXT("FloorRegion", "{0}층 · {1}"), Floor, RegionName));
}

void UWHPauseMenuWidget::Resume()
{
	if (UWHUIManagerSubsystem* UIManager = ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(GetOwningLocalPlayer()))
	{
		UIManager->PopWidget(this);
	}
	else
	{
		RemoveFromParent();
	}
}

void UWHPauseMenuWidget::HandleResumeClicked()
{
	Resume();
}

void UWHPauseMenuWidget::HandleSettingsClicked()
{
	const UWHUIManagerSubsystem* UIManager = ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(GetOwningLocalPlayer());
	if (UWHSettingsViewModel* SettingsVM = UIManager ? UIManager->GetSettingsViewModel() : nullptr)
	{
		SettingsVM->Open();
	}
}

void UWHPauseMenuWidget::HandleRecordArchiveClicked()
{
	const UWHUIManagerSubsystem* UIManager = ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(GetOwningLocalPlayer());
	if (UWHRecordArchiveViewModel* Archive = UIManager ? UIManager->GetRecordArchiveViewModel() : nullptr)
	{
		Archive->Open();
	}
}

void UWHPauseMenuWidget::HandleSuspendClicked()
{
	UWHUIManagerSubsystem* UIManager = ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(GetOwningLocalPlayer());
	if (!UIManager)
	{
		return;
	}
	FWHConfirmPromptArgs Args;
	Args.Message = LOCTEXT("SuspendMessage", "저장하고 허브로 나갈까요?");
	Args.Detail = LOCTEXT("SuspendDetail", "마지막 저장 지점(층 시작·화톳불)부터 이어 할 수 있습니다.");
	Args.ConfirmLabel = LOCTEXT("SuspendConfirm", "나가기");
	Args.CancelLabel = LOCTEXT("Cancel", "취소");
	Args.OnConfirm = [WeakThis = TWeakObjectPtr<ThisClass>(this)]()
	{
		ThisClass* Menu = WeakThis.Get();
		APlayerController* PC = Menu ? Menu->GetOwningPlayer() : nullptr;
		if (!PC)
		{
			return;
		}
		UWHSessionSubsystem* Session = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<UWHSessionSubsystem>() : nullptr;
		Menu->Resume();
		if (Session)
		{
			Session->ReturnToHub();
		}
	};
	UIManager->ShowConfirmPrompt(MoveTemp(Args));
}

void UWHPauseMenuWidget::HandleAbandonClicked()
{
	UWHUIManagerSubsystem* UIManager = ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(GetOwningLocalPlayer());
	if (!UIManager)
	{
		return;
	}
	FWHConfirmPromptArgs Args;
	Args.Message = LOCTEXT("AbandonMessage", "이번 등반을 포기할까요?");
	Args.Detail = LOCTEXT("AbandonDetail", "저장된 진행 상황이 사라지고 허브로 돌아갑니다.");
	Args.ConfirmLabel = LOCTEXT("AbandonConfirm", "포기");
	Args.CancelLabel = LOCTEXT("Cancel", "취소");
	Args.OnConfirm = [WeakThis = TWeakObjectPtr<ThisClass>(this)]()
	{
		ThisClass* Menu = WeakThis.Get();
		AWHPlayerController* PC = Menu ? Cast<AWHPlayerController>(Menu->GetOwningPlayer()) : nullptr;
		if (!PC)
		{
			return;
		}
		UWHSessionSubsystem* Session = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<UWHSessionSubsystem>() : nullptr;
		PC->Server_AbandonRun();
		Menu->Resume();
		if (Session)
		{
			Session->ReturnToHub();
		}
	};
	UIManager->ShowConfirmPrompt(MoveTemp(Args));
}

void UWHPauseMenuWidget::HandleMainMenuClicked()
{
	UWHUIManagerSubsystem* UIManager = ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(GetOwningLocalPlayer());
	if (!UIManager)
	{
		return;
	}
	FWHConfirmPromptArgs Args;
	Args.Message = LOCTEXT("MainMenuMessage", "메인 화면으로 돌아갈까요?");
	if (bInRun)
	{
		Args.Detail = LOCTEXT("MainMenuDetail", "마지막 저장 지점(층 시작·화톳불)부터 이어 할 수 있습니다.");
	}
	Args.ConfirmLabel = LOCTEXT("MainMenuConfirm", "돌아가기");
	Args.CancelLabel = LOCTEXT("Cancel", "취소");
	Args.OnConfirm = [WeakThis = TWeakObjectPtr<ThisClass>(this)]()
	{
		ThisClass* Menu = WeakThis.Get();
		APlayerController* PC = Menu ? Menu->GetOwningPlayer() : nullptr;
		if (!PC)
		{
			return;
		}
		UWHSessionSubsystem* Session = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<UWHSessionSubsystem>() : nullptr;
		Menu->Resume();
		if (Session)
		{
			Session->ReturnToMainMenu();
		}
	};
	UIManager->ShowConfirmPrompt(MoveTemp(Args));
}

void UWHPauseMenuWidget::HandleQuitClicked()
{
	UWHUIManagerSubsystem* UIManager = ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(GetOwningLocalPlayer());
	if (!UIManager)
	{
		return;
	}
	FWHConfirmPromptArgs Args;
	Args.Message = LOCTEXT("QuitMessage", "게임을 종료할까요?");
	if (bInRun)
	{
		Args.Detail = LOCTEXT("QuitDetail", "마지막 저장 지점(층 시작·화톳불)부터 이어 할 수 있습니다.");
	}
	Args.ConfirmLabel = LOCTEXT("QuitConfirm", "종료");
	Args.CancelLabel = LOCTEXT("Cancel", "취소");
	Args.OnConfirm = [WeakPC = TWeakObjectPtr<APlayerController>(GetOwningPlayer())]()
	{
		if (APlayerController* QuitPC = WeakPC.Get())
		{
			UKismetSystemLibrary::QuitGame(QuitPC, QuitPC, EQuitPreference::Quit, false);
		}
	};
	UIManager->ShowConfirmPrompt(MoveTemp(Args));
}

#undef LOCTEXT_NAMESPACE
