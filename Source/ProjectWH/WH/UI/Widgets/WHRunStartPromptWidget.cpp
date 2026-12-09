#include "WHRunStartPromptWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/WidgetSwitcher.h"
#include "Components/WidgetSwitcherSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Font.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Styling/CoreStyle.h"
#include "WH/Core/SaveGame/WHRunSaveGame.h"
#include "WH/Core/SaveGame/WHRunSaveSubsystem.h"
#include "WH/Core/Session/WHSessionSubsystem.h"
#include "WH/UI/Core/WHUIManagerSubsystem.h"
#include "WH/UI/Core/WHUISettings.h"
#include "WH/UI/Core/WHUISound.h"
#include "WH/UI/Widgets/WHToggleButton.h"

#define LOCTEXT_NAMESPACE "WHRunStart"

namespace
{
	// 층 로딩화면과 같은 톤
	const FLinearColor BackgroundColor(FColor(0x0A, 0x09, 0x08, 0xF2));
	const FLinearColor DimColor(0.f, 0.f, 0.f, 0.6f);
	const FLinearColor AccentColor(FColor(0xA8, 0x90, 0x60));
	const FLinearColor TextColor(FColor(0xDA, 0xD3, 0xC5));
	const FLinearColor SubTextColor(FColor(0xB8, 0xB0, 0xA2));
	// 파티 보드 시드 스위치·입력칸 색 (WBP_WHPartyBoard 값 그대로)
	const FLinearColor SwitchOffColor(0.042311f, 0.036889f, 0.030713f);
	const FLinearColor KnobOffColor(0.102242f, 0.088656f, 0.072272f);
	const FLinearColor InputFillColor(0.006049f, 0.005182f, 0.004391f);
	const FLinearColor InputOutlineColor(0.027321f, 0.024158f, 0.021219f);
	const FLinearColor InputTextColor(0.701102f, 0.651406f, 0.558340f);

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

void UWHRunStartPromptWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildLayout();
}

void UWHRunStartPromptWidget::NativeConstruct()
{
	Super::NativeConstruct();
	RefreshMode();
	if (PrimaryButton)
	{
		PrimaryButton->SetKeyboardFocus();
	}
}

void UWHRunStartPromptWidget::BuildLayout()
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

	MessageText = MakeText(WidgetTree, 20, TEXT("Light"), TextColor);
	MessageText->SetAutoWrapText(true);
	if (UVerticalBoxSlot* MessageSlot = Column->AddChildToVerticalBox(MessageText))
	{
		MessageSlot->SetHorizontalAlignment(HAlign_Fill);
	}

	// 시드 고정 스위치 + 입력칸. 모양은 허브 파티 보드(WBP_WHPartyBoard)의 시드 스위치·입력칸과 같게
	UVerticalBox* Seed = WidgetTree->ConstructWidget<UVerticalBox>();
	SeedRow = Seed;
	if (UVerticalBoxSlot* SeedSlot = Column->AddChildToVerticalBox(Seed))
	{
		SeedSlot->SetHorizontalAlignment(HAlign_Fill);
		SeedSlot->SetPadding(FMargin(0.f, 28.f, 0.f, 0.f));
	}

	UHorizontalBox* SwitchRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	Seed->AddChildToVerticalBox(SwitchRow);

	UTextBlock* SeedLabel = MakeText(WidgetTree, 15, TEXT("Light"), SubTextColor);
	SeedLabel->SetText(LOCTEXT("FixSeed", "시드 고정"));
	if (UHorizontalBoxSlot* LabelSlot = SwitchRow->AddChildToHorizontalBox(SeedLabel))
	{
		LabelSlot->SetVerticalAlignment(VAlign_Center);
	}
	if (UHorizontalBoxSlot* SpacerSlot = SwitchRow->AddChildToHorizontalBox(WidgetTree->ConstructWidget<USpacer>()))
	{
		SpacerSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	// 스위치: 테두리만 있는 틀(켜면 금색 테두리) 안에서 네모 손잡이가 왼쪽(끔)/오른쪽(켬, 금색)
	SeedSwitch = WidgetTree->ConstructWidget<UWHToggleButton>();
	FButtonStyle SwitchStyle = SeedSwitch->GetStyle();
	const FSlateRoundedBoxBrush SwitchOff(FLinearColor::Transparent, 0.f, SwitchOffColor, 1.f);
	SwitchStyle.SetNormal(SwitchOff).SetHovered(SwitchOff).SetDisabled(SwitchOff)
		.SetPressed(FSlateRoundedBoxBrush(FLinearColor::Transparent, 0.f, AccentColor, 1.f))
		.SetNormalPadding(FMargin(0.f)).SetPressedPadding(FMargin(0.f));
	SeedSwitch->SetStyle(SwitchStyle);
	WHUISound::ApplyClickSound(SeedSwitch);
	SeedSwitch->OnClicked.AddDynamic(this, &ThisClass::HandleSeedSwitchClicked);
	if (UHorizontalBoxSlot* SwitchSlot = SwitchRow->AddChildToHorizontalBox(SeedSwitch))
	{
		SwitchSlot->SetVerticalAlignment(VAlign_Center);
	}

	USizeBox* SwitchSize = WidgetTree->ConstructWidget<USizeBox>();
	SwitchSize->SetWidthOverride(66.f);
	SwitchSize->SetHeightOverride(36.f);
	SeedSwitch->SetContent(SwitchSize);

	SeedKnob = WidgetTree->ConstructWidget<UWidgetSwitcher>();
	SwitchSize->SetContent(SeedKnob);
	for (const bool bOn : { false, true })
	{
		USizeBox* KnobSize = WidgetTree->ConstructWidget<USizeBox>();
		KnobSize->SetWidthOverride(12.f);
		KnobSize->SetHeightOverride(12.f);
		UBorder* Knob = WidgetTree->ConstructWidget<UBorder>();
		Knob->SetBrush(FSlateRoundedBoxBrush(bOn ? AccentColor : KnobOffColor, 0.f));
		KnobSize->SetContent(Knob);
		if (UWidgetSwitcherSlot* KnobSlot = Cast<UWidgetSwitcherSlot>(SeedKnob->AddChild(KnobSize)))
		{
			KnobSlot->SetHorizontalAlignment(bOn ? HAlign_Right : HAlign_Left);
			KnobSlot->SetVerticalAlignment(VAlign_Center);
			KnobSlot->SetPadding(bOn ? FMargin(0.f, 0.f, 10.5f, 0.f) : FMargin(10.5f, 0.f, 0.f, 0.f));
		}
	}

	// 입력칸 + 안내 (켰을 때만)
	UVerticalBox* InputArea = WidgetTree->ConstructWidget<UVerticalBox>();
	SeedInputArea = InputArea;
	if (UVerticalBoxSlot* AreaSlot = Seed->AddChildToVerticalBox(InputArea))
	{
		AreaSlot->SetPadding(FMargin(0.f, 18.f, 0.f, 0.f));
	}

	USizeBox* InputSize = WidgetTree->ConstructWidget<USizeBox>();
	InputSize->SetHeightOverride(48.f);
	InputArea->AddChildToVerticalBox(InputSize);

	SeedInput = WidgetTree->ConstructWidget<UEditableTextBox>();
	FEditableTextBoxStyle InputStyle = SeedInput->GetWidgetStyle();
	const FSlateRoundedBoxBrush InputBrush(InputFillColor, 0.f, InputOutlineColor, 1.f);
	InputStyle.SetBackgroundImageNormal(InputBrush)
		.SetBackgroundImageHovered(InputBrush)
		.SetBackgroundImageFocused(InputBrush)
		.SetBackgroundImageReadOnly(InputBrush)
		.SetFont(MakeFont(15, TEXT("Light")))
		.SetForegroundColor(FSlateColor(InputTextColor))
		.SetFocusedForegroundColor(FSlateColor(InputTextColor))
		.SetPadding(FMargin(21.f, 0.f));
	SeedInput->SetWidgetStyle(InputStyle);
	SeedInput->SetHintText(LOCTEXT("SeedInputHint", "시드 입력"));
	InputSize->SetContent(SeedInput);

	UTextBlock* SeedHint = MakeText(WidgetTree, 14, TEXT("Light"), SubTextColor);
	SeedHint->SetJustification(ETextJustify::Left);
	SeedHint->SetText(LOCTEXT("SeedSameTower", "같은 시드를 입력하면 같은 탑이 생성된다."));
	if (UVerticalBoxSlot* HintSlot = InputArea->AddChildToVerticalBox(SeedHint))
	{
		HintSlot->SetPadding(FMargin(0.f, 15.f, 0.f, 0.f));
	}
	SetUseSeed(false);

	UHorizontalBox* Buttons = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (UVerticalBoxSlot* ButtonsSlot = Column->AddChildToVerticalBox(Buttons))
	{
		ButtonsSlot->SetHorizontalAlignment(HAlign_Center);
		ButtonsSlot->SetPadding(FMargin(0.f, 36.f, 0.f, 0.f));
	}

	// 왼쪽이 물러서기(취소/포기), 오른쪽이 진행(등반/이어 하기)
	SecondaryButton = MakeButton(SecondaryLabel, false);
	PrimaryButton = MakeButton(PrimaryLabel, true);
	for (UButton* Button : { SecondaryButton.Get(), PrimaryButton.Get() })
	{
		if (UHorizontalBoxSlot* ButtonSlot = Buttons->AddChildToHorizontalBox(Button))
		{
			ButtonSlot->SetPadding(FMargin(10.f, 0.f));
		}
	}
	SecondaryButton->OnClicked.AddDynamic(this, &ThisClass::HandleSecondaryClicked);
	PrimaryButton->OnClicked.AddDynamic(this, &ThisClass::HandlePrimaryClicked);
}

UButton* UWHRunStartPromptWidget::MakeButton(TObjectPtr<UTextBlock>& OutLabel, bool bPrimary)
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
	WHUISound::ApplyClickSound(Button);

	OutLabel = MakeText(WidgetTree, 16, bPrimary ? TEXT("Medium") : TEXT("Light"), bPrimary ? TextColor : SubTextColor);
	Button->SetContent(OutLabel);
	return Button;
}

void UWHRunStartPromptWidget::RefreshMode()
{
	const UGameInstance* GameInstance = GetGameInstance();
	UWHRunSaveSubsystem* RunSave = GameInstance ? GameInstance->GetSubsystem<UWHRunSaveSubsystem>() : nullptr;
	const UWHRunSaveGame* SaveGame = RunSave ? RunSave->LoadSuspendedRun() : nullptr;

	Mode = SaveGame ? EMode::Resume : EMode::Start;
	SeedRow->SetVisibility(SaveGame ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	if (SaveGame)
	{
		MessageText->SetText(SaveGame->Checkpoint == EWHRunCheckpointType::Bonfire
			? FText::Format(LOCTEXT("SuspendedAtBonfire", "{0}층 화톳불에서 멈춘 등반이 있습니다."), SaveGame->Floor)
			: FText::Format(LOCTEXT("SuspendedAtFloorStart", "{0}층 입구에서 멈춘 등반이 있습니다."), SaveGame->Floor));
		PrimaryLabel->SetText(LOCTEXT("Resume", "이어 하기"));
		SecondaryLabel->SetText(LOCTEXT("Abandon", "포기"));
	}
	else
	{
		MessageText->SetText(LOCTEXT("StartPrompt", "등반을 시작하시겠습니까?"));
		PrimaryLabel->SetText(LOCTEXT("Start", "등반"));
		SecondaryLabel->SetText(LOCTEXT("Cancel", "취소"));
	}
	UE_LOG(LogTemp, Log, TEXT("[WHRunStartPrompt] Showing %s prompt"), Mode == EMode::Resume ? TEXT("resume/abandon") : TEXT("start/cancel"));
}

void UWHRunStartPromptWidget::HandlePrimaryClicked()
{
	const UGameInstance* GameInstance = GetGameInstance();
	if (!GameInstance)
	{
		return;
	}

	if (Mode == EMode::Resume)
	{
		UWHRunSaveSubsystem* RunSave = GameInstance->GetSubsystem<UWHRunSaveSubsystem>();
		if (RunSave && RunSave->ResumeSuspendedRun())
		{
			ClosePrompt();
			return;
		}
		// 저장이 그새 못 쓰게 됐으면(버전 불일치 등 — 불러오며 지워진다) 새 등반 확인으로
		RefreshMode();
		return;
	}

	// 파티 보드와 같은 규칙: 0 이상, int32 범위의 숫자만
	int32 Seed = -1;
	if (bUseSeed)
	{
		const FString SeedString = SeedInput->GetText().ToString().TrimStartAndEnd();
		const int64 Parsed = SeedString.IsNumeric() ? FCString::Atoi64(*SeedString) : -1;
		if (Parsed < 0 || Parsed > MAX_int32)
		{
			MessageText->SetText(LOCTEXT("InvalidSeed", "시드는 0 이상의 숫자로 입력해 주세요."));
			return;
		}
		Seed = static_cast<int32>(Parsed);
	}

	UWHSessionSubsystem* Sessions = GameInstance->GetSubsystem<UWHSessionSubsystem>();
	if (Sessions && Sessions->StartSoloRun(Seed))
	{
		ClosePrompt();
		return;
	}
	MessageText->SetText(LOCTEXT("StartFailed", "지금은 등반을 시작할 수 없습니다."));
}

void UWHRunStartPromptWidget::HandleSecondaryClicked()
{
	if (Mode == EMode::Resume)
	{
		// "이탈"로 기록하고 저장을 지운 뒤, 새 등반을 할지 묻는다
		const UGameInstance* GameInstance = GetGameInstance();
		if (UWHRunSaveSubsystem* RunSave = GameInstance ? GameInstance->GetSubsystem<UWHRunSaveSubsystem>() : nullptr)
		{
			RunSave->AbandonSuspendedRun();
		}
		RefreshMode();
		return;
	}
	ClosePrompt();
}

void UWHRunStartPromptWidget::HandleSeedSwitchClicked()
{
	SetUseSeed(!bUseSeed);
	if (bUseSeed)
	{
		SeedInput->SetKeyboardFocus();
	}
}

void UWHRunStartPromptWidget::SetUseSeed(bool bInUseSeed)
{
	bUseSeed = bInUseSeed;
	SeedSwitch->SetPressedLook(bUseSeed);
	SeedKnob->SetActiveWidgetIndex(bUseSeed ? 1 : 0);
	SeedInputArea->SetVisibility(bUseSeed ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

void UWHRunStartPromptWidget::ClosePrompt()
{
	if (UWHUIManagerSubsystem* UIManager = ULocalPlayer::GetSubsystem<UWHUIManagerSubsystem>(GetOwningLocalPlayer()))
	{
		UIManager->PopWidget(this);
		return;
	}
	RemoveFromParent();
}

#undef LOCTEXT_NAMESPACE
