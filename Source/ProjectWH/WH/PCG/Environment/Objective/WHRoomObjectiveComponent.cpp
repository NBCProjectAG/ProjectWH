#include "WHRoomObjectiveComponent.h"
#include "WH/PCG/WHRoomComponent.h"
#include "WH/PCG/Environment/Sacrifice/WHRoomSacrificeComponent.h"
#include "WH/PCG/Environment/InfChallenge/WHRoomInfChallengeComponent.h"
#include "WH/PCG/Environment/Breakables/WHBreakableSpawnerLinkComponent.h"
#include "WH/PCG/Environment/Breakables/WHBreakableProp.h"
#include "WH/PCG/Environment/Escort/WHCartEscortComponent.h"
#include "WH/Interaction/WHChoiceRoomComponent.h"
#include "Rooms/DungeonRoomBase.h"
#include "WH/Core/WHGameState.h"
#include "WH/Core/Flow/WHRunStateManagerComponent.h"
#include "Components/ChildActorComponent.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"

#define LOCTEXT_NAMESPACE "WHRoomObjective"

namespace
{
    const FLinearColor ObjectiveGold(.830770f,.637597f,.278894f);
    const FLinearColor ObjectiveBody(.90f,.88f,.83f);
    const FLinearColor ObjectiveDivider(.584078f,.371238f,.107023f,.6f);
}

// ---------------------------------------------------------------- Widget

UWHRoomObjectiveWidget::UWHRoomObjectiveWidget(const FObjectInitializer& ObjectInitializer):Super(ObjectInitializer)
{
    // 저주방 안내창·WBP_WHTutorialObjective와 같은 에셋.
    static ConstructorHelpers::FObjectFinder<UTexture2D> Frame(TEXT("/Game/WH/UI/Textures/T_WHUI_Bar_Frame.T_WHUI_Bar_Frame"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Divider(TEXT("/Game/WH/UI/Textures/T_WHUI_Fade_H.T_WHUI_Fade_H"));
    static ConstructorHelpers::FObjectFinder<UObject> TitleFontAsset(TEXT("/Game/WH/UI/Fonts/Font_WHUI_Title.Font_WHUI_Title"));
    static ConstructorHelpers::FObjectFinder<UObject> BodyFontAsset(TEXT("/Game/WH/UI/Fonts/Font_WHUI_Body.Font_WHUI_Body"));
    FrameTexture=Frame.Object;DividerTexture=Divider.Object;TitleFont=TitleFontAsset.Object;BodyFont=BodyFontAsset.Object;
}

UTextBlock* UWHRoomObjectiveWidget::MakeText(UObject* Font, float Size, const FLinearColor& Color)
{
    auto* Text=WidgetTree->ConstructWidget<UTextBlock>();
    if (Font) Text->SetFont(FSlateFontInfo(Font,FMath::RoundToInt(Size),TEXT("Regular")));
    else { auto Info=Text->GetFont();Info.Size=FMath::RoundToInt(Size);Text->SetFont(Info); }
    Text->SetColorAndOpacity(FSlateColor(Color));
    return Text;
}

void UWHRoomObjectiveWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    const float S=PanelScale;
    // 폭을 고정해야 긴 문장이 안내창 안에서 줄바꿈된다. 높이는 내용에 맞춘다.
    auto* Root=WidgetTree->ConstructWidget<USizeBox>();Root->SetWidthOverride(PanelWidth*S);
    WidgetTree->RootWidget=Root;
    auto* Background=WidgetTree->ConstructWidget<UBorder>();Root->SetContent(Background);
    if (FrameTexture)
    {
        FSlateBrush Brush;Brush.SetResourceObject(FrameTexture);Brush.DrawAs=ESlateBrushDrawType::Box;Brush.Margin=FMargin(.25f);
        Background->SetBrush(Brush);Background->SetBrushColor(FLinearColor::White);
    }
    else Background->SetBrushColor(FLinearColor(.015f,.02f,.035f,.94f));
    Background->SetPadding(FMargin(28*S));
    auto* Column=WidgetTree->ConstructWidget<UVerticalBox>();Background->SetContent(Column);

    Title=MakeText(TitleFont,24*S,ObjectiveGold);Title->SetAutoWrapText(true);Column->AddChildToVerticalBox(Title);
    auto AddDivider=[&]()->UWidget*
    {
        auto* Size=WidgetTree->ConstructWidget<USizeBox>();Size->SetHeightOverride(2);
        auto* Image=WidgetTree->ConstructWidget<UImage>();
        if (DividerTexture) Image->SetBrushFromTexture(DividerTexture);
        Image->SetColorAndOpacity(ObjectiveDivider);Size->SetContent(Image);
        Column->AddChildToVerticalBox(Size)->SetPadding(FMargin(0,10*S,0,10*S));
        return Size;
    };
    AddDivider();
    Lines=WidgetTree->ConstructWidget<UVerticalBox>();Column->AddChildToVerticalBox(Lines);
    ProgressDivider=AddDivider();

    // 진행 수치는 윗줄, 강조 문구(등급·남은 시간)는 아랫줄. 한 줄에 두면 창 폭을 넘어 밖으로 삐져나온다.
    auto* Row=WidgetTree->ConstructWidget<UVerticalBox>();Column->AddChildToVerticalBox(Row);ProgressRow=Row;
    ProgressText=MakeText(BodyFont,22*S,FLinearColor::White);ProgressText->SetAutoWrapText(true);
    Row->AddChildToVerticalBox(ProgressText);
    AccentText=MakeText(BodyFont,22*S,ObjectiveGold);AccentText->SetAutoWrapText(true);
    Row->AddChildToVerticalBox(AccentText)->SetPadding(FMargin(0,4*S,0,0));
    SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UWHRoomObjectiveWidget::PresentObjective(const FText& Heading, const TArray<FText>& Descriptions)
{
    if (!Title || !Lines) return;
    const float S=PanelScale;
    Title->SetText(Heading);
    while (LineTexts.Num()<Descriptions.Num())
    {
        auto* Row=WidgetTree->ConstructWidget<UHorizontalBox>();Lines->AddChildToVerticalBox(Row)->SetPadding(FMargin(0,4*S));
        auto* Bullet=MakeText(BodyFont,24*S,ObjectiveGold);Bullet->SetText(FText::FromString(TEXT("·")));
        Row->AddChildToHorizontalBox(Bullet)->SetPadding(FMargin(0,0,10*S,0));
        auto* Text=MakeText(BodyFont,24*S,ObjectiveBody);Text->SetAutoWrapText(true);
        // Auto 슬롯은 자동 줄바꿈 폭이 좁게 잡히므로 남은 폭을 모두 쓰는 Fill로 둔다.
        Row->AddChildToHorizontalBox(Text)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        LineTexts.Add(Text);
    }
    for (int32 I=0;I<LineTexts.Num();++I)
    {
        const bool bVisible=Descriptions.IsValidIndex(I);
        Lines->GetChildAt(I)->SetVisibility(bVisible?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
        if (bVisible) LineTexts[I]->SetText(Descriptions[I]);
    }
}

void UWHRoomObjectiveWidget::SetProgress(const FText& Progress, const FText& Accent, const FLinearColor& AccentColor)
{
    if (!ProgressText || !AccentText) return;
    // 진행 수치가 없는 단계(시작 전 안내)는 아래 구분선과 진행 줄을 접는다.
    const ESlateVisibility RowVisibility=Progress.IsEmpty()?ESlateVisibility::Collapsed:ESlateVisibility::HitTestInvisible;
    if (ProgressDivider) ProgressDivider->SetVisibility(RowVisibility);
    if (ProgressRow) ProgressRow->SetVisibility(RowVisibility);
    if (!ProgressText->GetText().EqualTo(Progress)) ProgressText->SetText(Progress);
    if (!AccentText->GetText().EqualTo(Accent)) AccentText->SetText(Accent);
    AccentText->SetColorAndOpacity(FSlateColor(AccentColor));
    AccentText->SetVisibility(Accent.IsEmpty()?ESlateVisibility::Collapsed:ESlateVisibility::HitTestInvisible);
}

// ---------------------------------------------------------------- Component

UWHRoomObjectiveComponent::UWHRoomObjectiveComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick=true;
    WidgetClass=UWHRoomObjectiveWidget::StaticClass();
    StructureName=LOCTEXT("DefaultStructure","오두막");
    MonsterName=LOCTEXT("DefaultMonster","고블린");
    GradeColors.Add(TEXT("Perfect"),ObjectiveGold);
    GradeColors.Add(TEXT("Excellent"),FLinearColor(.63f,.43f,.82f));
    GradeColors.Add(TEXT("Great"),FLinearColor(.31f,.56f,.84f));
    GradeColors.Add(TEXT("Good"),FLinearColor(.35f,.63f,.35f));
    GradeColors.Add(TEXT("Normal"),FLinearColor(.70f,.70f,.70f));
}

void UWHRoomObjectiveComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHRoomObjectiveComponent,bShowPanel);
    DOREPLIFETIME(UWHRoomObjectiveComponent,bPreStart);
    DOREPLIFETIME(UWHRoomObjectiveComponent,CountA);
    DOREPLIFETIME(UWHRoomObjectiveComponent,CountB);
    DOREPLIFETIME(UWHRoomObjectiveComponent,LivingMonsters);
    DOREPLIFETIME(UWHRoomObjectiveComponent,bFailed);
}

void UWHRoomObjectiveComponent::BeginPlay()
{
    Super::BeginPlay();
    AActor* Owner=GetOwner();
    Room=Owner->FindComponentByClass<UWHRoomComponent>();
    Sacrifice=Owner->FindComponentByClass<UWHRoomSacrificeComponent>();
    InfChallenge=Owner->FindComponentByClass<UWHRoomInfChallengeComponent>();
    HutLinks=Owner->FindComponentByClass<UWHBreakableSpawnerLinkComponent>();
    ChoiceRoom=Owner->FindComponentByClass<UWHChoiceRoomComponent>();
}

void UWHRoomObjectiveComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    for (auto& Pair:LocalWidgets) if (auto* Widget=Pair.Value.Get()) Widget->RemoveFromParent();
    LocalWidgets.Reset();LocalPreStart.Reset();
    Super::EndPlay(EndPlayReason);
}

void UWHRoomObjectiveComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime,TickType,ThisTickFunction);
    if (GetOwner()->HasAuthority())
    {
        ServerUpdateAccumulator+=DeltaTime;
        if (ServerUpdateAccumulator>=.2f) { ServerUpdateAccumulator=0.f;UpdateServerState(); }
    }
    if (GetNetMode()!=NM_DedicatedServer) UpdateLocalPresentation();
}

void UWHRoomObjectiveComponent::UpdateServerState()
{
    const UWHRoomComponent* RoomComp=Room.Get();
    bool bShow=RoomComp && RoomComp->GetRoomState()==EWHRoomStateType::Active;
    // 무한도전방: 감옥과 상호작용하기 전에는 시작 안내, 투표 중에는 숨김, 도전을 고른 뒤 전투 중에는 목표 안내.
    bool bBeforeStart=false;
    if (bShow && ObjectiveType==EWHRoomObjectiveType::InfChallenge)
    {
        const auto* Challenge=InfChallenge.Get();
        bBeforeStart=Challenge && Challenge->State==EWHInfChallengeStateType::WaitingChoice && !PreStartHeading.IsEmpty();
        bShow=bBeforeStart || (Challenge && Challenge->State==EWHInfChallengeStateType::Combat);
    }
    if (bShow && ObjectiveType==EWHRoomObjectiveType::Sacrifice)
        bShow=Sacrifice.IsValid() && Sacrifice->State!=EWHSacrificeState::RewardReady;
    // 종방: 종을 울리기 전에는 시작 안내.
    if (bShow && ObjectiveType==EWHRoomObjectiveType::Bell)
        bBeforeStart=RoomComp->HasPendingSpawnerChoice();

    int32 A=0,B=0,Living=0;bool bFail=false;
    if (RoomComp) Living=RoomComp->GetLivingRoomMonsters().Num();
    if (ObjectiveType==EWHRoomObjectiveType::Cart)
    {
        // 수레는 방 BP의 자식 액터라 BeginPlay 시점에 아직 없을 수 있어 찾을 때까지 다시 찾는다.
        if (!Cart.IsValid())
        {
            TInlineComponentArray<UChildActorComponent*> Children(GetOwner());
            for (const auto* Child:Children)
                if (AActor* Actor=Child->GetChildActor())
                    if (auto* Escort=Actor->FindComponentByClass<UWHCartEscortComponent>()) { Cart=Escort;break; }
        }
        if (const auto* Escort=Cart.Get())
        {
            A=FMath::FloorToInt(Escort->GetRouteProgress()*100.f);
            B=Escort->MaxHealth>0.f?FMath::CeilToInt(FMath::Clamp(Escort->CurrentHealth/Escort->MaxHealth,0.f,1.f)*100.f):0;
            bFail=Escort->State==EWHCartEscortState::Destroyed;
            if (Escort->State==EWHCartEscortState::Arrived) bShow=false;
        }
    }
    else if (ObjectiveType==EWHRoomObjectiveType::Door)
    {
        if (const auto* Choice=ChoiceRoom.Get()) { A=Choice->GetRoomCount();B=Choice->GetOpenedRoomCount(); }
    }
    else if (ObjectiveType==EWHRoomObjectiveType::Hut)
    {
        if (const auto* Links=HutLinks.Get())
        {
            TInlineComponentArray<UChildActorComponent*> Children(GetOwner());
            for (const auto& Link:Links->Links)
            {
                UChildActorComponent** Child=Children.FindByPredicate([&](const UChildActorComponent* C){return C->GetFName()==Link.PropComponentName;});
                if (!Child) continue;
                ++A;
                // 부서진 뒤 사라진 오두막도 파괴로 센다.
                const auto* Prop=Cast<AWHBreakableProp>((*Child)->GetChildActor());
                if (!IsValid(Prop) || Prop->bBroken) ++B;
            }
        }
    }
    if (bShowPanel!=bShow || bPreStart!=bBeforeStart || CountA!=A || CountB!=B || LivingMonsters!=Living || bFailed!=bFail)
    {
        bShowPanel=bShow;bPreStart=bBeforeStart;CountA=A;CountB=B;LivingMonsters=Living;bFailed=bFail;
        GetOwner()->ForceNetUpdate();
    }
}

bool UWHRoomObjectiveComponent::IsPawnInRoom(const APawn* Pawn) const
{
    if (!Pawn) return false;
    const auto* OwnerRoom=Cast<ADungeonRoomBase>(GetOwner());
    if (!OwnerRoom) return true;
    const FVector P=OwnerRoom->GetActorTransform().InverseTransformPosition(Pawn->GetActorLocation());
    return P.X>=0.f && P.X<=OwnerRoom->RoomDimensions.Depth && FMath::Abs(P.Y)<=OwnerRoom->RoomDimensions.Width*.5f;
}

void UWHRoomObjectiveComponent::BuildProgress(FText& Progress, FText& Accent, FLinearColor& AccentColor) const
{
    Accent=FText::GetEmpty();AccentColor=FLinearColor::White;
    if (bPreStart) { Progress=FText::GetEmpty();return; }
    switch (ObjectiveType)
    {
    case EWHRoomObjectiveType::Sacrifice:
        if (const auto* Ritual=Sacrifice.Get())
        {
            const float Elapsed=Ritual->GetElapsedSeconds();
            Progress=FText::Format(LOCTEXT("SacrificeProgress","제물 {0} / {1}    경과 {2}초"),
                Ritual->SacrificeCount,Ritual->RequiredSacrifices,FMath::FloorToInt(Elapsed));
            // 의식 시작 전에는 시간이 흐르지 않으므로 등급을 보여주지 않는다.
            if (Ritual->State==EWHSacrificeState::Waiting) return;
            // 지금 끝내면 받을 등급: 제한 시간이 가장 짧으면서 아직 지나지 않은 규칙.
            const FWHRitualRewardRule* Best=nullptr;
            for (const auto& Rule:Ritual->RewardRules)
                if (Elapsed<=Rule.WithinSeconds && (!Best || Rule.WithinSeconds<Best->WithinSeconds)) Best=&Rule;
            const FName Grade=Best?Best->Grade:Ritual->FallbackGrade;
            Accent=Best
                ? FText::Format(LOCTEXT("SacrificeGradeTimed","현재 등급 {0} · {1}초까지"),FText::FromName(Grade),FMath::RoundToInt(Best->WithinSeconds))
                : FText::Format(LOCTEXT("SacrificeGrade","현재 등급 {0}"),FText::FromName(Grade));
            if (const FLinearColor* Color=GradeColors.Find(Grade)) AccentColor=*Color;
            return;
        }
        break;
    case EWHRoomObjectiveType::InfChallenge:
        if (const auto* Challenge=InfChallenge.Get())
        {
            Progress=FText::Format(LOCTEXT("InfProgress","웨이브 {0} / {1}    처치 완료 {2}"),
                FMath::Clamp(Challenge->CurrentWave,0,Challenge->Waves.Num()),Challenge->Waves.Num(),Challenge->ClearedWaveCount);
            if (Challenge->bUseTimeLimit)
            {
                Accent=FText::Format(LOCTEXT("InfRemaining","남은 시간 {0}초"),FMath::CeilToInt(Challenge->GetRemainingSeconds()));
                AccentColor=ObjectiveGold;
            }
            return;
        }
        break;
    case EWHRoomObjectiveType::Hut:
        Progress=FText::Format(LOCTEXT("HutProgress","{0} {1} / {2} 파괴    남은 {3} {4}"),StructureName,CountB,CountA,MonsterName,LivingMonsters);
        return;
    case EWHRoomObjectiveType::Bell:
        Progress=FText::Format(LOCTEXT("BellProgress","남은 {0} {1}"),MonsterName,LivingMonsters);
        return;
    case EWHRoomObjectiveType::Cart:
        Progress=FText::Format(LOCTEXT("CartProgress","이동 {0}%    수레 체력 {1}%"),CountA,CountB);
        if (bFailed)
        {
            Accent=LOCTEXT("CartFailed","수레가 부서졌습니다 · 남은 적을 처치하세요");
            AccentColor=FLinearColor(.85f,.30f,.25f);
        }
        return;
    case EWHRoomObjectiveType::Door:
        Progress=FText::Format(LOCTEXT("DoorProgress","열린 문 {0} / {1}    남은 몬스터 {2}"),CountB,CountA,LivingMonsters);
        return;
    }
    Progress=FText::GetEmpty();
}

void UWHRoomObjectiveComponent::UpdateLocalPresentation()
{
    // 런 결과 화면(승리·패배)이 뜨면 그 위에 겹치지 않도록 숨긴다. 런 페이즈는 GameState로 복제된다.
    bool bRunResult=false;
    if (const auto* GameState=GetWorld()->GetGameState<AWHGameState>())
        if (const auto* RunState=GameState->GetRunStateManagerComponent())
            bRunResult=RunState->GetCurrentPhaseType()==EWHRunPhaseType::RunResult;
    for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
    {
        APlayerController* PC=It->Get();
        if (!PC || !PC->IsLocalController()) continue;
        UWHRoomObjectiveWidget* Widget=LocalWidgets.FindRef(PC).Get();
        if (bShowPanel && !bRunResult && WidgetClass && IsPawnInRoom(PC->GetPawn()))
        {
            if (!Widget)
            {
                Widget=CreateWidget<UWHRoomObjectiveWidget>(PC,WidgetClass);
                if (!Widget) continue;
                // 저주방 안내창과 같은 좌측 상단 위치.
                Widget->AddToViewport(200);Widget->SetAlignmentInViewport(FVector2D::ZeroVector);
                Widget->SetPositionInViewport(FVector2D(32.f,32.f),false);
                LocalWidgets.Add(PC,Widget);LocalPreStart.Remove(PC);
            }
            // 단계(시작 전 / 진행 중)가 바뀔 때만 제목·설명을 다시 그린다.
            if (const bool* Drawn=LocalPreStart.Find(PC);!Drawn || *Drawn!=bPreStart)
            {
                Widget->PresentObjective(bPreStart?PreStartHeading:Heading,bPreStart?PreStartDescriptions:Descriptions);
                LocalPreStart.Add(PC,bPreStart);
            }
            FText Progress,Accent;FLinearColor AccentColor;
            BuildProgress(Progress,Accent,AccentColor);
            Widget->SetProgress(Progress,Accent,AccentColor);
        }
        else if (Widget) { Widget->RemoveFromParent();LocalWidgets.Remove(PC);LocalPreStart.Remove(PC); }
    }
}

#undef LOCTEXT_NAMESPACE
