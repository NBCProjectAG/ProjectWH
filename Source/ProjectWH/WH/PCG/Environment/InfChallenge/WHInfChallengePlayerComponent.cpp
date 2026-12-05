#include "WHInfChallengePlayerComponent.h"
#include "WHRoomInfChallengeComponent.h"
#include "WH/UI/Core/WHUIManagerSubsystem.h"
#include "WH/UI/Core/WHUISound.h"
#include "WH/UI/Core/WHUISettings.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Engine/LocalPlayer.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "WHInfChallenge"

UWHInfChallengePlayerComponent::UWHInfChallengePlayerComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = .1f;
}

UWHInfChallengePlayerComponent* UWHInfChallengePlayerComponent::GetOrCreate(APlayerController* PC)
{
	if (!PC || !PC->HasAuthority()) return nullptr;
	if (auto* Found = PC->FindComponentByClass<UWHInfChallengePlayerComponent>()) return Found;
	auto* Created = NewObject<UWHInfChallengePlayerComponent>(PC);
	PC->AddInstanceComponent(Created);
	Created->RegisterComponent();
	return Created;
}

void UWHInfChallengePlayerComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UWHInfChallengePlayerComponent, Decision);
}

void UWHInfChallengePlayerComponent::AssignDecision(UWHRoomInfChallengeComponent* Challenge)
{
	if (!GetOwner()->HasAuthority()) return;
	Decision = Challenge;
	GetOwner()->ForceNetUpdate();
}

void UWHInfChallengePlayerComponent::Server_SubmitChoice_Implementation(UWHRoomInfChallengeComponent* Challenge, int32 Id, EWHInfChoiceType Choice)
{
	APlayerController* PC = Cast<APlayerController>(GetOwner());
	if (PC && IsValid(Challenge) && Challenge == Decision)
		Challenge->SubmitChoice(PC->PlayerState, Id, Choice);
	else UE_LOG(LogTemp,Warning,TEXT("[InfChallenge] Vote transport rejected: player=%s room=%s assigned=%s"),*GetNameSafe(PC),*GetNameSafe(Challenge),*GetNameSafe(Decision));
}

void UWHInfChallengePlayerComponent::SubmitLocalChoice(EWHInfChoiceType Choice)
{
	auto* PC=Cast<APlayerController>(GetOwner());
	if (!PC || !PC->IsLocalController() || !IsValid(Decision)) return;
	const TWeakObjectPtr<UWHRoomInfChallengeComponent> Pending=Decision;
	const int32 Id=Decision->DecisionId;
	GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this,[this,Pending,Id,Choice]()
	{
		if (Pending.IsValid() && Decision==Pending.Get() && Decision->DecisionId==Id) Server_SubmitChoice(Decision,Id,Choice);
	}));
}

void UWHInfChallengePlayerComponent::CloseWidget()
{
	if (!Widget) return;
	if (auto* PC = Cast<APlayerController>(GetOwner()))
		if (auto* LP = PC->GetLocalPlayer())
			if (auto* UI = LP->GetSubsystem<UWHUIManagerSubsystem>()) UI->PopWidget(Widget);
	Widget->RemoveFromParent();
	Widget = nullptr;
}

void UWHInfChallengePlayerComponent::TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Fn)
{
	Super::TickComponent(Delta, Type, Fn);
	APlayerController* PC = Cast<APlayerController>(GetOwner());
	if (!PC || !PC->IsLocalController()) return;
	const bool bShow = IsValid(Decision) && Decision->State == EWHInfChallengeStateType::Deciding
		&& Decision->IsLocalViewerInRoom(PC->GetPawn());
	if (!bShow) { CloseWidget(); return; }
	if (!Widget)
	{
		if (auto* LP = PC->GetLocalPlayer())
			if (auto* UI = LP->GetSubsystem<UWHUIManagerSubsystem>())
			{
				const TSubclassOf<UUserWidget> Class = Decision->ChoiceWidgetClass ? Decision->ChoiceWidgetClass.Get() : UWHInfChallengeChoiceWidget::StaticClass();
				Widget = Cast<UWHInfChallengeChoiceWidget>(UI->PushWidget(EWHUILayerType::Menu, Class));
				if (Widget) Widget->SetDecision(Decision, this);
			}
	}
}

void UWHInfChallengePlayerComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	CloseWidget();
	Super::EndPlay(Reason);
}

void UWHInfChallengeChoiceWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	// 화면에 붙기(RebuildWidget) 전에 루트가 있어야 그려진다. NativeConstruct에서 만들면 빈 SSpacer만 남는다.
	// WBP 디자이너에 루트를 직접 만든 경우에는 그 트리를 그대로 쓴다.
	if (WidgetTree->RootWidget) return;
	const FWHInfChallengeChoiceSettingsStruct& S = GetDefault<UWHUISettings>()->InfChallengeChoice;
	auto MakeText = [this](const FSlateFontInfo& Font, const FLinearColor& Color)
	{
		auto* Text = WidgetTree->ConstructWidget<UTextBlock>(); Text->SetFont(Font); Text->SetColorAndOpacity(FSlateColor(Color)); return Text;
	};

	// 화면 가운데 창 하나: 제목·구분선·경고 문구 → 버튼 두 개 → 남은 시간 막대
	auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Canvas;
	auto* Panel = WidgetTree->ConstructWidget<UBorder>();
	Panel->SetBrush(FSlateRoundedBoxBrush(S.PanelColor, 0.f, S.AccentColor.CopyWithNewOpacity(.4f), 1.f));
	Panel->SetPadding(S.PanelPadding);
	auto* PanelSlot = Canvas->AddChildToCanvas(Panel);
	PanelSlot->SetAnchors(FAnchors(.5f,.5f)); PanelSlot->SetAlignment(FVector2D(.5f,.5f)); PanelSlot->SetAutoSize(true);
	auto* Width = WidgetTree->ConstructWidget<USizeBox>(); Width->SetWidthOverride(S.PanelWidth - S.PanelPadding.Left - S.PanelPadding.Right); Panel->SetContent(Width);
	auto* Column = WidgetTree->ConstructWidget<UVerticalBox>(); Width->SetContent(Column);

	auto* Title = MakeText(S.TitleFont, S.AccentColor); Title->SetText(LOCTEXT("Title", "무한 도전"));
	Column->AddChildToVerticalBox(Title)->SetPadding(FMargin(0.f, 0.f, 0.f, 12.f));
	auto* Line = WidgetTree->ConstructWidget<UBorder>(); Line->SetBrushColor(S.GoldPaleColor.CopyWithNewOpacity(.45f)); Line->SetPadding(FMargin(0.f, .5f));
	Column->AddChildToVerticalBox(Line)->SetPadding(FMargin(0.f, 0.f, 0.f, 16.f));
	Warning = MakeText(S.BodyFont, S.TextColor); Warning->SetAutoWrapText(true); Warning->SetLineHeightPercentage(1.15f);
	Column->AddChildToVerticalBox(Warning)->SetPadding(FMargin(0.f, 0.f, 0.f, 24.f));

	Risk = MakeChoiceButton(Column, true, RiskLabel);
	Pass = MakeChoiceButton(Column, false, PassLabel);
	Risk->OnClicked.AddDynamic(this, &ThisClass::ChooseRisk); Pass->OnClicked.AddDynamic(this, &ThisClass::ChoosePass);

	TimeBar = WidgetTree->ConstructWidget<UProgressBar>();
	FProgressBarStyle BarStyle = TimeBar->GetWidgetStyle();
	BarStyle.SetBackgroundImage(FSlateColorBrush(S.AccentColor.CopyWithNewOpacity(.18f)));
	BarStyle.SetFillImage(FSlateColorBrush(FLinearColor::White));
	BarStyle.SetMarqueeImage(FSlateNoResource());
	TimeBar->SetWidgetStyle(BarStyle); TimeBar->SetFillColorAndOpacity(S.AccentColor);
	auto* BarSize = WidgetTree->ConstructWidget<USizeBox>(); BarSize->SetHeightOverride(2.f); BarSize->SetContent(TimeBar);
	Column->AddChildToVerticalBox(BarSize)->SetPadding(FMargin(0.f, 14.f, 0.f, 8.f));
	TimeText = MakeText(S.TimerFont, S.TextSubColor);
	Column->AddChildToVerticalBox(TimeText)->SetHorizontalAlignment(HAlign_Right);
}

UButton* UWHInfChallengeChoiceWidget::MakeChoiceButton(UVerticalBox* Column, bool bRisk, TObjectPtr<UTextBlock>& OutLabel)
{
	const FWHInfChallengeChoiceSettingsStruct& S = GetDefault<UWHUISettings>()->InfChallengeChoice;
	auto* Button = WidgetTree->ConstructWidget<UButton>();
	// ESC 메뉴 버튼과 같은 상태: 기본 40% 테두리 → 호버 18% 채움 → 누름 32%. 도전 버튼은 빨강 테두리
	const FLinearColor Accent = bRisk ? S.DangerColor : S.AccentColor;
	const FSlateRoundedBoxBrush Normal(S.ButtonColor, 0.f, Accent.CopyWithNewOpacity(bRisk ? .55f : .4f), 1.f);
	FButtonStyle Style = Button->GetStyle();
	Style.SetNormal(Normal);
	Style.SetHovered(FSlateRoundedBoxBrush(Accent.CopyWithNewOpacity(.18f), 0.f, Accent, 1.f));
	Style.SetPressed(FSlateRoundedBoxBrush(Accent.CopyWithNewOpacity(.32f), 0.f, Accent, 1.f));
	Style.SetDisabled(Normal);
	Style.SetNormalPadding(S.ButtonPadding);
	Style.SetPressedPadding(FMargin(S.ButtonPadding.Left, S.ButtonPadding.Top + 1.f, S.ButtonPadding.Right, S.ButtonPadding.Bottom - 1.f));
	Button->SetStyle(Style);
	WHUISound::ApplyClickSound(Button);
	OutLabel = WidgetTree->ConstructWidget<UTextBlock>();
	OutLabel->SetFont(bRisk ? S.RiskButtonFont : S.ButtonFont);
	OutLabel->SetColorAndOpacity(FSlateColor(bRisk ? S.TextColor : S.ButtonSubTextColor));
	Button->SetContent(OutLabel);
	if (auto* ButtonSlot = Cast<UButtonSlot>(Button->GetContentSlot())) ButtonSlot->SetHorizontalAlignment(HAlign_Left);
	Column->AddChildToVerticalBox(Button)->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
	return Button;
}

void UWHInfChallengeChoiceWidget::MarkPicked(EWHInfChoiceType Choice)
{
	if (Picked != EWHInfChoiceType::None) return;
	Picked = Choice;
	const FWHInfChallengeChoiceSettingsStruct& S = GetDefault<UWHUISettings>()->InfChallengeChoice;
	UButton* Chosen = Choice == EWHInfChoiceType::Risk ? Risk : Pass;
	UButton* Other = Choice == EWHInfChoiceType::Risk ? Pass : Risk;
	FButtonStyle Style = Chosen->GetStyle();
	const FSlateRoundedBoxBrush PickedBrush(S.AccentColor.CopyWithNewOpacity(.22f), 0.f, S.GoldPaleColor, 1.f);
	Style.SetNormal(PickedBrush); Style.SetDisabled(PickedBrush);
	Chosen->SetStyle(Style);
	Other->SetRenderOpacity(S.UnpickedOpacity);
	Risk->SetIsEnabled(false); Pass->SetIsEnabled(false);
}

void UWHInfChallengeChoiceWidget::SetDecision(UWHRoomInfChallengeComponent* Challenge, UWHInfChallengePlayerComponent* InTransport)
{
	Decision = Challenge; Transport = InTransport; AssignedDecisionId = Challenge ? Challenge->DecisionId : 0;
}

void UWHInfChallengeChoiceWidget::NativeTick(const FGeometry& Geometry, float Delta)
{
	Super::NativeTick(Geometry, Delta);
	if (!IsValid(Decision) || !Warning) return;
	Warning->SetText(Decision->WarningText);
	Warning->SetVisibility(Decision->bShowWarningText ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	RiskLabel->SetText(Decision->RiskButtonText); PassLabel->SetText(Decision->PassButtonText);
	if (Picked == EWHInfChoiceType::None)
	{
		const bool bCanVote = GetOwningPlayer() && Decision->CanPlayerVote(GetOwningPlayer()->PlayerState);
		Risk->SetIsEnabled(bCanVote); Pass->SetIsEnabled(bCanVote);
	}
	if (!TimeBar) return;
	// 마감되면 정해진 쪽으로 자동 선택된다: "12초 뒤 그냥 지나간다"
	const FWHInfChallengeChoiceSettingsStruct& S = GetDefault<UWHUISettings>()->InfChallengeChoice;
	const float Left = Decision->GetDecisionRemainingSeconds();
	TimeBar->SetPercent(Decision->VoteTimeout > 0.f ? Left / Decision->VoteTimeout : 0.f);
	TimeBar->SetFillColorAndOpacity(Left <= S.WarningSeconds ? S.DangerColor : S.AccentColor);
	const FText& AutoChoice = Decision->VoteTimeoutResult == EWHInfChoiceType::Risk ? Decision->RiskButtonText : Decision->PassButtonText;
	TimeText->SetText(FText::Format(LOCTEXT("TimeLeft", "{0}초 뒤 {1}"), FText::AsNumber(FMath::CeilToInt(Left)), AutoChoice));
}

void UWHInfChallengeChoiceWidget::ChooseRisk() { if (Transport && Decision && Transport->Decision==Decision && Decision->DecisionId==AssignedDecisionId) { MarkPicked(EWHInfChoiceType::Risk); Transport->SubmitLocalChoice(EWHInfChoiceType::Risk); } }
void UWHInfChallengeChoiceWidget::ChoosePass() { if (Transport && Decision && Transport->Decision==Decision && Decision->DecisionId==AssignedDecisionId) { MarkPicked(EWHInfChoiceType::Pass); Transport->SubmitLocalChoice(EWHInfChoiceType::Pass); } }

void UWHInfChallengeHUDWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	// 선택창과 같은 이유로 루트는 화면에 붙기 전에 만든다.
	if (WidgetTree->RootWidget) return;
	auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(); WidgetTree->RootWidget = Canvas;
	Label = WidgetTree->ConstructWidget<UTextBlock>(); Label->SetJustification(ETextJustify::Center);
	auto* LabelSlot = Canvas->AddChildToCanvas(Label); LabelSlot->SetAnchors(FAnchors(.5f,0)); LabelSlot->SetAlignment(FVector2D(.5f,0)); LabelSlot->SetPosition(FVector2D(0,100)); LabelSlot->SetAutoSize(true);
}

void UWHInfChallengeHUDWidget::ShowChallenge(UWHRoomInfChallengeComponent* Challenge, const FText& Result)
{
	if (!Label || !Challenge) return;
	FString Text = Result.ToString();
	if (Challenge->State == EWHInfChallengeStateType::Combat)
	{
		if (!Text.IsEmpty()) Text += TEXT("\n");
		Text += FString::Printf(TEXT("무한 도전 · 웨이브 %d / %d · 완료 %d"), Challenge->CurrentWave, Challenge->Waves.Num(), Challenge->ClearedWaveCount);
		if (Challenge->bUseTimeLimit && Challenge->bShowCountdown) Text += FString::Printf(TEXT("\n남은 시간 %.0f초"), FMath::CeilToFloat(Challenge->GetRemainingSeconds()));
	}
	else if (Challenge->State == EWHInfChallengeStateType::Lowering) Text += TEXT("\n감옥과 보상이 내려옵니다.");
	else if (Challenge->State == EWHInfChallengeStateType::RewardReady) Text += TEXT("\n보상 획득 가능 · ") + Challenge->RewardGrade.ToString();
	else if (Challenge->State == EWHInfChallengeStateType::Failed) Text += TEXT("\n설정/스폰 오류로 도전이 종료되었습니다.");
	Label->SetText(FText::FromString(Text));
}

#undef LOCTEXT_NAMESPACE
