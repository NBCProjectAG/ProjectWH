#include "WHInfChallengePlayerComponent.h"
#include "WHRoomInfChallengeComponent.h"
#include "WH/UI/Core/WHUIManagerSubsystem.h"
#include "WH/UI/Core/WHUISound.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Engine/LocalPlayer.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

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
	auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Canvas;
	auto* Panel = WidgetTree->ConstructWidget<UBorder>();
	Panel->SetBrushColor(FLinearColor(.025f,.02f,.015f,.97f));
	Panel->SetPadding(FMargin(28.f));
	auto* PanelSlot = Canvas->AddChildToCanvas(Panel);
	PanelSlot->SetAnchors(FAnchors(.5f,.5f)); PanelSlot->SetAlignment(FVector2D(.5f,.5f)); PanelSlot->SetAutoSize(true);
	auto* Column = WidgetTree->ConstructWidget<UVerticalBox>(); Panel->SetContent(Column);
	Warning = WidgetTree->ConstructWidget<UTextBlock>(); Warning->SetWrapTextAt(600.f); Column->AddChildToVerticalBox(Warning);
	VoteStatus = WidgetTree->ConstructWidget<UTextBlock>(); Column->AddChildToVerticalBox(VoteStatus);
	Risk = WidgetTree->ConstructWidget<UButton>(); RiskLabel = WidgetTree->ConstructWidget<UTextBlock>(); Risk->SetContent(RiskLabel); Column->AddChildToVerticalBox(Risk);
	Pass = WidgetTree->ConstructWidget<UButton>(); PassLabel = WidgetTree->ConstructWidget<UTextBlock>(); Pass->SetContent(PassLabel); Column->AddChildToVerticalBox(Pass);
	Risk->OnClicked.AddDynamic(this, &ThisClass::ChooseRisk); Pass->OnClicked.AddDynamic(this, &ThisClass::ChoosePass);
	WHUISound::ApplyClickSound(Risk); WHUISound::ApplyClickSound(Pass);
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
	const bool bCanVote = GetOwningPlayer() && Decision->CanPlayerVote(GetOwningPlayer()->PlayerState);
	Risk->SetIsEnabled(bCanVote); Pass->SetIsEnabled(bCanVote);
	VoteStatus->SetText(FText::FromString(FString::Printf(TEXT("찬성 %d / 지나가기 %d / 대상 %d%s"), Decision->RiskVotes, Decision->PassVotes, Decision->VoterCount,
		Decision->EffectiveDecisionType == EWHInfDecisionType::Host ? TEXT(" · 방장 선택") : TEXT(""))));
}

void UWHInfChallengeChoiceWidget::ChooseRisk() { if (Transport && Decision && Transport->Decision==Decision && Decision->DecisionId==AssignedDecisionId) Transport->SubmitLocalChoice(EWHInfChoiceType::Risk); }
void UWHInfChallengeChoiceWidget::ChoosePass() { if (Transport && Decision && Transport->Decision==Decision && Decision->DecisionId==AssignedDecisionId) Transport->SubmitLocalChoice(EWHInfChoiceType::Pass); }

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
