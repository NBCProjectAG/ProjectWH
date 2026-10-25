#include "WHRitualDebugWidget.h"
#include "WHRoomSacrificeComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"

void UWHRitualDebugWidget::SetRitual(UWHRoomSacrificeComponent* InRitual)
{
	Ritual=InRitual;
}

void UWHRitualDebugWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	UBorder* Panel=WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(),TEXT("RitualDebugPanel"));
	Panel->SetBrushColor(FLinearColor(.015f,.02f,.025f,.88f));
	Panel->SetPadding(FMargin(14.f,10.f));
	Label=WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),TEXT("RitualDebugText"));
	FSlateFontInfo Font=Label->GetFont();Font.Size=19;Label->SetFont(Font);
	Label->SetColorAndOpacity(FSlateColor(FLinearColor(1.f,.88f,.65f)));
	Label->SetAutoWrapText(true);Panel->SetContent(Label);WidgetTree->RootWidget=Panel;
}

void UWHRitualDebugWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetDesiredSizeInViewport(FVector2D(340.f,120.f));
	SetPositionInViewport(FVector2D(24.f,110.f));
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UWHRitualDebugWidget::NativeTick(const FGeometry& Geometry,float DeltaTime)
{
	Super::NativeTick(Geometry,DeltaTime);
	if (!Label || !Ritual.IsValid()) { SetVisibility(ESlateVisibility::Hidden);return; }
	const UWHRoomSacrificeComponent* C=Ritual.Get();
	const APlayerController* PC=GetOwningPlayer();
	const bool Show=C->bShowDebugCounter && PC && C->IsLocalViewerInRoom(PC->GetPawn());
	SetRenderOpacity(Show ? 1.f : 0.f); // Keep ticking so a local editor toggle can show it again.
	if (!Show) return;
	const TCHAR* State=TEXT("대기 - 상자와 상호작용");
	if (C->State==EWHSacrificeState::Running) State=TEXT("의식 진행 중");
	else if (C->State==EWHSacrificeState::Completing) State=TEXT("완료 - 상자 복귀 중");
	else if (C->State==EWHSacrificeState::RewardReady) State=TEXT("완료 - 보상 획득 가능");
	const TCHAR* Last=TEXT("-");
	switch (C->LastDeathResult)
	{
	case EWHSacrificeDeathResult::Offering: Last=TEXT("제물 인정 (+1)");break;
	case EWHSacrificeDeathResult::Outside: Last=TEXT("마법진 밖 (+0)");break;
	case EWHSacrificeDeathResult::WrongType: Last=TEXT("대상 종류 불일치 (+0)");break;
	case EWHSacrificeDeathResult::Completion: Last=TEXT("완료에 따른 소멸 (+0)");break;
	default: break;
	}
	const FString Text=FString::Printf(TEXT("[개발용] 제물 %d / %d\n%s  |  %.1f초\n마지막 사망: %s"),C->SacrificeCount,C->RequiredSacrifices,State,C->GetElapsedSeconds(),Last);
	if (Text!=PreviousText) { Label->SetText(FText::FromString(Text));PreviousText=Text; }
}
