#include "WHBansheeRainDebuff.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "GameFramework/Character.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Combat/WHCombatSettings.h"
#include "WH/Core/WHSettingsAssetUtils.h"
#include "NativeGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "Rendering/DrawElements.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_RainMoveMultiplier,"Data.Monster.Banshee.Rain.MoveMultiplier");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_RainTakenMultiplier,"Data.Monster.Banshee.Rain.TakenMultiplier");

UWHBansheeRainDebuffEffect::UWHBansheeRainDebuffEffect()
{
    DurationPolicy=EGameplayEffectDurationType::Infinite;
    auto Add=[&](const FGameplayAttribute& Attribute,FGameplayTag Tag)
    {
        FGameplayModifierInfo M;M.Attribute=Attribute;M.ModifierOp=EGameplayModOp::MultiplyCompound;
        FSetByCallerFloat Value;Value.DataTag=Tag;M.ModifierMagnitude=FGameplayEffectModifierMagnitude(Value);Modifiers.Add(M);
    };
    Add(UWHCharacterAttributeSet::GetMoveSpeedAttribute(),TAG_RainMoveMultiplier);
    Add(UWHCharacterAttributeSet::GetDamageTakenMultiplierAttribute(),TAG_RainTakenMultiplier);
}
UWHBansheeRainDebuffComponent::UWHBansheeRainDebuffComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick=true;PrimaryComponentTick.TickInterval=.05f;
}
void UWHBansheeRainDebuffComponent::Apply(ACharacter* Target,AActor* Source,float Slow,float Taken,float Linger,bool bBlockJump,float Darkness,int32 Stage,const FIntVector& Counts,const FWHBansheeHandprintStyle& Style)
{
    if(!IsValid(Target)||!Target->HasAuthority()||!Target->IsPlayerControlled()||!IsValid(Source)) return;
    auto* Ability=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
    if(!Ability||Ability->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return;
    auto* C=Target->FindComponentByClass<UWHBansheeRainDebuffComponent>();
    if(!C){C=NewObject<UWHBansheeRainDebuffComponent>(Target);C->RegisterComponent();}
    C->ASC=Ability;
    FExposure& E=C->Exposures.FindOrAdd(Source);
    E.Style=Style.Clamped();
    E.Counts=FIntVector(FMath::Clamp(Counts.X,0,16),FMath::Clamp(Counts.Y,0,16),FMath::Clamp(Counts.Z,0,16));
    E.Stage=FMath::Clamp(Stage,1,3);
    E.Slow=FMath::Clamp(Slow,0.f,95.f);E.Taken=FMath::Clamp(Taken,0.f,500.f);E.Linger=FMath::Max(0.f,Linger);E.Expires=-1.;E.bBlockJump=bBlockJump;E.Darkness=FMath::Clamp(Darkness,0.f,1.f);
    C->Refresh();
}
void UWHBansheeRainDebuffComponent::Leave(ACharacter* Target,AActor* Source)
{
    if(!IsValid(Target)||!Target->HasAuthority()) return;
    auto* C=Target->FindComponentByClass<UWHBansheeRainDebuffComponent>();if(!C) return;
    if(FExposure* E=C->Exposures.Find(Source))
        if(E->Expires<0.) E->Expires=C->GetWorld()->GetTimeSeconds()+E->Linger;
    C->Refresh();
}
void UWHBansheeRainDebuffComponent::TickComponent(float Delta,ELevelTick TickType,FActorComponentTickFunction* Function)
{
    Super::TickComponent(Delta,TickType,Function);
    if(GetOwner()->HasAuthority())
    {
        Refresh();
        if(Exposures.IsEmpty()){ClearEffect();SetControl(false,0);DestroyComponent();return;}
    }
    // 소유권과 컨트롤러가 복제된 뒤에도 적용되도록 확인한다. 관전자에는 UI를 만들지 않는다.
    ApplyControl();
}
void UWHBansheeRainDebuffComponent::Refresh()
{
    if(!ASC.IsValid()) {Exposures.Empty();SetControl(false,0);return;}
    if(ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"))))
    {Exposures.Empty();ClearEffect();SetStatusIcon(false);SetControl(false,0);return;}
    const double Now=GetWorld()->GetTimeSeconds();float Slow=0.f,Taken=0.f,Darkness=0.f;bool bJump=false,bInside=false;double LastExpiry=Now;int32 Stage=0;FIntVector Counts=FIntVector::ZeroValue;FWHBansheeHandprintStyle SelectedStyle;int32 StyleStage=-1;
    for(auto It=Exposures.CreateIterator();It;++It)
    {
        FExposure& E=It.Value();
        if(!It.Key().IsValid()&&E.Expires<0.) E.Expires=Now+E.Linger;
        if(E.Expires>=0.&&Now>=E.Expires){It.RemoveCurrent();continue;}
        if(E.Stage>StyleStage){SelectedStyle=E.Style;StyleStage=E.Stage;}
        Stage=FMath::Max(Stage,E.Stage);
        Counts.X=FMath::Max(Counts.X,E.Counts.X);Counts.Y=FMath::Max(Counts.Y,E.Counts.Y);Counts.Z=FMath::Max(Counts.Z,E.Counts.Z);
        bInside|=E.Expires<0.;LastExpiry=FMath::Max(LastExpiry,E.Expires);
        Slow=FMath::Max(Slow,E.Slow);Taken=FMath::Max(Taken,E.Taken);Darkness=FMath::Max(Darkness,E.Darkness);bJump|=E.bBlockJump;
    }
    if(bInside)
    {
        if(VisionReleaseStarted>=0.){VisionReleaseStarted=-1.;GetOwner()->ForceNetUpdate();}
    }
    else if(!Exposures.IsEmpty()&&VisionReleaseStarted<0.)
    {
        VisionReleaseStarted=Now;VisionReleaseDuration=FMath::Max(.01f,static_cast<float>(LastExpiry-Now));
        GetOwner()->ForceNetUpdate();
    }
    if(!(VisionHandprintStyle==SelectedStyle)){VisionHandprintStyle=SelectedStyle;GetOwner()->ForceNetUpdate();}
    if(VisionHandprintCounts!=Counts){VisionHandprintCounts=Counts;GetOwner()->ForceNetUpdate();}
    if(VisionStage!=Stage){VisionStage=Stage;GetOwner()->ForceNetUpdate();}
    SetControl(bJump,Darkness);
    SetStatusIcon(!Exposures.IsEmpty());
    if(Exposures.IsEmpty()||(Slow<=0.f&&Taken<=0.f)){ClearEffect();return;}
    // 원래 수치를 덮어쓰지 않고 자신이 붙인 GE만 제거한다. 다른 버프와 장비 효과는 유지한다.
    if(!Effect.IsValid()||!ASC->GetActiveGameplayEffect(Effect))
    {
        FGameplayEffectSpec Spec(GetDefault<UWHBansheeRainDebuffEffect>(),ASC->MakeEffectContext(),1.f);
        Spec.SetSetByCallerMagnitude(TAG_RainMoveMultiplier,1.f-Slow/100.f);
        Spec.SetSetByCallerMagnitude(TAG_RainTakenMultiplier,1.f+Taken/100.f);
        Effect=ASC->ApplyGameplayEffectSpecToSelf(Spec);
    }
    else if(!FMath::IsNearlyEqual(Slow,AppliedSlow)||!FMath::IsNearlyEqual(Taken,AppliedTaken))
    {
        ASC->UpdateActiveGameplayEffectSetByCallerMagnitude(Effect,TAG_RainMoveMultiplier,1.f-Slow/100.f);
        ASC->UpdateActiveGameplayEffectSetByCallerMagnitude(Effect,TAG_RainTakenMultiplier,1.f+Taken/100.f);
    }
    AppliedSlow=Slow;AppliedTaken=Taken;
}
void UWHBansheeRainDebuffComponent::ClearEffect()
{
    if(ASC.IsValid()&&Effect.IsValid()) ASC->RemoveActiveGameplayEffect(Effect);
    Effect.Invalidate();AppliedSlow=AppliedTaken=-1.f;
}
void UWHBansheeRainDebuffComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    ClearEffect();SetStatusIcon(false);RestoreControl();Super::EndPlay(Reason);
}
void UWHBansheeRainDebuffComponent::SetStatusIcon(bool bShow)
{
    // 체력바 위 아이콘 전용 GE. 수치 GE(Effect)는 감속·피해 증가가 0이면 떼지만 아이콘은 노출되어 있는 동안 유지한다.
    UAbilitySystemComponent* Ability=ASC.Get();
    const bool bActive=Ability&&StatusEffect.IsValid()&&Ability->GetActiveGameplayEffect(StatusEffect);
    if(!bShow)
    {
        if(bActive) Ability->RemoveActiveGameplayEffect(StatusEffect);
        StatusEffect.Invalidate();return;
    }
    if(bActive||!Ability) return;
    UWHCombatSettings* Settings=GetMutableDefault<UWHCombatSettings>();
    if(!Settings->LoadedBansheeRainStatusEffect)
        Settings->LoadedBansheeRainStatusEffect=WHKeepSettingsAsset(Settings->BansheeRainStatusEffect.LoadSynchronous());
    if(!Settings->LoadedBansheeRainStatusEffect) return;
    FGameplayEffectSpec Spec(Settings->LoadedBansheeRainStatusEffect.GetDefaultObject(),Ability->MakeEffectContext(),1.f);
    StatusEffect=Ability->ApplyGameplayEffectSpecToSelf(Spec);
}

void UWHBansheeRainDebuffComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(UWHBansheeRainDebuffComponent,bJumpBlocked,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UWHBansheeRainDebuffComponent,VisionDarkness,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UWHBansheeRainDebuffComponent,VisionStage,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UWHBansheeRainDebuffComponent,VisionHandprintStyle,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UWHBansheeRainDebuffComponent,VisionHandprintCounts,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UWHBansheeRainDebuffComponent,VisionReleaseStarted,COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UWHBansheeRainDebuffComponent,VisionReleaseDuration,COND_OwnerOnly);
}
void UWHBansheeRainDebuffComponent::SetControl(bool bJump,float Darkness)
{
    if(bJumpBlocked!=bJump||!FMath::IsNearlyEqual(VisionDarkness,Darkness))
    {bJumpBlocked=bJump;VisionDarkness=Darkness;GetOwner()->ForceNetUpdate();}
    ApplyControl();
}
void UWHBansheeRainDebuffComponent::OnRep_Control(){ApplyControl();}
void UWHBansheeRainDebuffComponent::ApplyControl()
{
    auto* C=Cast<ACharacter>(GetOwner());if(!C)return;
    auto* Move=C->GetCharacterMovement();
    // 실제 서버 판정과 소유 클라이언트 예측에만 적용한다. 이동·회피·낙하는 그대로 둔다.
    if(Move&&(C->HasAuthority()||C->IsLocallyControlled()))
    {
        if(bJumpBlocked)
        {
            if(!bSavedJump){bPreviousJumpAllowed=Move->MovementState.bCanJump;bSavedJump=true;}
            Move->SetJumpAllowed(false);C->StopJumping();
        }
        else if(bSavedJump){Move->SetJumpAllowed(bPreviousJumpAllowed);bSavedJump=false;}
    }
    auto* PC=Cast<APlayerController>(C->GetController());
    if(VisionDarkness>0.f&&C->IsLocallyControlled()&&PC&&PC->IsLocalController()&&GetNetMode()!=NM_DedicatedServer)
    {
        if(!VisionWidget)
        {
            VisionWidget=CreateWidget<UWHBansheeRainVisionWidget>(PC);
            if(VisionWidget){VisionWidget->SetVisibility(ESlateVisibility::HitTestInvisible);VisionWidget->AddToPlayerScreen(-10);}
        }
        if(VisionWidget)
        {
            VisionWidget->Darkness=VisionDarkness;
            VisionWidget->HandprintStyle=VisionHandprintStyle;
            if(VisionReleaseStarted<0.) VisionWidget->SetStage(VisionStage,VisionHandprintCounts);
            const auto* GS=GetWorld()->GetGameState();
            VisionWidget->SetRelease(VisionReleaseStarted,VisionReleaseDuration,GS?GS->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds());
        }
    }
    else if(VisionWidget){VisionWidget->RemoveFromParent();VisionWidget=nullptr;}
}
void UWHBansheeRainDebuffComponent::RestoreControl()
{
    if(bSavedJump) if(auto* C=Cast<ACharacter>(GetOwner())) if(auto* Move=C->GetCharacterMovement()) Move->SetJumpAllowed(bPreviousJumpAllowed);
    bSavedJump=false;
    if(VisionWidget){VisionWidget->RemoveFromParent();VisionWidget=nullptr;}
}
UWHBansheeRainVisionWidget::UWHBansheeRainVisionWidget(const FObjectInitializer& Initializer):Super(Initializer)
{
    static ConstructorHelpers::FObjectFinder<UTexture2D> Print(TEXT("/Game/WH/Monster/VFX/Banshee/CursedRain/T_CurseHandprint.T_CurseHandprint"));
    HandprintTexture=Print.Object;
}
void UWHBansheeRainVisionWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if(!HandprintTexture) HandprintTexture=LoadObject<UTexture2D>(nullptr,TEXT("/Game/WH/Monster/VFX/Banshee/CursedRain/T_CurseHandprint.T_CurseHandprint"));
    ForceVolatile(true);SetClipping(EWidgetClipping::ClipToBounds);
}
int32 UWHBansheeRainVisionWidget::NativePaint(const FPaintArgs& Args,const FGeometry& G,const FSlateRect& Clip,FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle& Style,bool bEnabled) const
{
    const int32 Base=Super::NativePaint(Args,G,Clip,Out,Layer,Style,bEnabled);
    // 중앙은 투명하고 가장자리로 갈수록 검게 좁아진다. 카메라나 방 전체 포스트프로세스는 변경하지 않는다.
    TArray<FSlateVertex> V;TArray<SlateIndex> I;const FVector2f Size(G.GetLocalSize());
    constexpr int32 Segments=64,Rings=12;
    for(int32 R=0;R<=Rings;++R)
    {
        const float Radius=.25f+1.3f*R/Rings;
        const float Alpha=FMath::SmoothStep(.25f,.95f,Radius)*FMath::Clamp(Darkness,0.f,1.f)*(1.f-FMath::SmoothStep(0.f,1.f,GetReleaseProgress()));
        for(int32 A=0;A<=Segments;++A)
        {
            const float Angle=2.f*PI*A/Segments;
            const FVector2f P=Size*.5f+FVector2f(FMath::Cos(Angle)*Size.X*.5f,FMath::Sin(Angle)*Size.Y*.5f)*Radius;
            V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(G.GetAccumulatedRenderTransform(),P,FVector2f(.5f,.5f),FColor(0,0,0,FMath::RoundToInt(255*Alpha))));
            if(R<Rings&&A<Segments){const SlateIndex B=R*(Segments+1)+A,N=B+Segments+1;I.Append({B,SlateIndex(B+1),N,SlateIndex(B+1),SlateIndex(N+1),N});}
        }
    }
    const auto Handle=FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
    FSlateDrawElement::MakeCustomVerts(Out,Base+1,Handle,V,I,nullptr,0,0);
    // 손금과 지문이 남은 실제 접촉 자국 텍스처를 쓴다. 손 모양을 선으로 그리던 테스트 연출은 제거했다.
    // 중앙 조준 영역과 아래쪽 HUD를 피해 가장자리에 자국을 겹친다. 이동하는 손보다 눌러 찍히는 흔적에 가깝다.
    if(!HandprintTexture)return Base+1;
    FSlateBrush Brush;Brush.SetResourceObject(HandprintTexture);Brush.ImageSize=FVector2D(HandprintTexture->GetSizeX(),HandprintTexture->GetSizeY());
    const auto PrintHandle=FSlateApplication::Get().GetRenderer()->GetResourceHandle(Brush);
    const float Age=GetWorld()?GetWorld()->GetTimeSeconds():0.f;
    for(const FGripPrint& P:Prints)
    {
        const float Appear=FMath::SmoothStep(0.f,1.f,FMath::Clamp(static_cast<float>(Age-P.Born)/.4f,0.f,1.f));
        const float Release=P.ReleaseAt<0.?-1.f:static_cast<float>((Age-P.ReleaseAt)/P.ReleaseDuration);
        if(Appear<=0.f||Release>=1.f) continue;
        const float H=Size.Y*P.Height*HandprintStyle.SizeMultiplier,W=H*HandprintTexture->GetSizeX()/HandprintTexture->GetSizeY();
        const float A=FMath::DegreesToRadians(P.Angle);const FVector2f Origin=P.Center*Size;
        TArray<FSlateVertex> Vertices;TArray<SlateIndex> Indices;
        // 원본 알파를 가진 작은 조각으로 나눈다. 손가락(UV 위쪽)부터 손바닥으로 부서지며 날아간다.
        constexpr int32 NX=24,NY=36;
        FRandomStream Random(P.Seed);
        for(int32 Y=0;Y<NY;++Y) for(int32 X=0;X<NX;++X)
        {
            const float U=(X+.5f)/NX,Vv=(Y+.5f)/NY;
            const float Noise=Random.FRand(),DriftX=Random.FRandRange(-1.f,1.f),DriftY=Random.FRandRange(.6f,1.5f);
            const float Start=P.ReleaseOrder*.28f+Vv*.45f+Noise*.06f;
            const float Gone=Release<0.f?0.f:FMath::Clamp((Release-Start)/.19f,0.f,1.f);
            if(Gone>=1.f) continue;
            const float Opacity=FMath::Clamp(P.Opacity*HandprintStyle.OpacityMultiplier,0.f,1.f)*Appear*(1.f-FMath::SmoothStep(0.f,1.f,Gone))*FMath::Clamp(Darkness/.85f,0.f,1.f);
            const float Shrink=1.f-.8f*Gone;
            const FVector2f Drift(DriftX*Size.Y*.055f*Gone,-DriftY*Size.Y*.10f*Gone);
            // 회전·재 이동까지 포함한 조각 경계로 중앙과 HUD를 보호한다.
            const FVector2f LocalCenter((U-.5f)*W,(Vv-.5f)*H);
            const FVector2f ScreenCenter=Origin+FVector2f(LocalCenter.X*FMath::Cos(A)-LocalCenter.Y*FMath::Sin(A),LocalCenter.X*FMath::Sin(A)+LocalCenter.Y*FMath::Cos(A))+Drift;
            const float Half=FMath::Sqrt(FMath::Square(W/NX)+FMath::Square(H/NY))*.5f;
            const FVector2f Normal=ScreenCenter/Size;
            const float DX=FMath::Max(0.f,FMath::Abs(Normal.X-.5f)-Half/Size.X)/.16f;
            const float DY=FMath::Max(0.f,FMath::Abs(Normal.Y-.5f)-Half/Size.Y)/.22f;
            if(DX*DX+DY*DY<=1.f)continue;
            if(Normal.Y+Half/Size.Y>.88f&&Normal.X+Half/Size.X>.32f&&Normal.X-Half/Size.X<.65f)continue;
            if(Normal.Y+Half/Size.Y>.80f&&Normal.X+Half/Size.X>.86f)continue;
            const SlateIndex B=Vertices.Num();
            const FVector2f Corners[]={{0,0},{1,0},{1,1},{0,1}};
            for(const FVector2f& Corner:Corners)
            {
                const FVector2f UV((X+Corner.X)/NX,(Y+Corner.Y)/NY);
                const FVector2f Local((U-.5f+(Corner.X-.5f)/NX*Shrink)*W,(Vv-.5f+(Corner.Y-.5f)/NY*Shrink)*H);
                const FVector2f Position=Origin+FVector2f(Local.X*FMath::Cos(A)-Local.Y*FMath::Sin(A),Local.X*FMath::Sin(A)+Local.Y*FMath::Cos(A))+Drift;
                const FColor Tint(170,135,190,FMath::RoundToInt(255*Opacity));
                Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(G.GetAccumulatedRenderTransform(),Position,FVector2f(P.bMirror?1.f-UV.X:UV.X,UV.Y),Tint));
            }
            Indices.Append({B,SlateIndex(B+1),SlateIndex(B+2),B,SlateIndex(B+2),SlateIndex(B+3)});
        }
        FSlateDrawElement::MakeCustomVerts(Out,Base+2,PrintHandle,Vertices,Indices,nullptr,0,0);
    }
    return Base+2;
}

void UWHBansheeRainVisionWidget::SetStage(int32 Stage,const FIntVector& Counts)
{
    StageCounts=Counts;
    Stage=FMath::Clamp(Stage,0,3);
    const double Now=GetWorld()?GetWorld()->GetTimeSeconds():0.;
    Prints.RemoveAll([&](const FGripPrint& P){return P.ReleaseAt>=0.&&Now>=P.ReleaseAt+P.ReleaseDuration;});
    for(int32 Band=0;Band<Stage;++Band)
    {
        // 재진입 때 남아 있는 같은 띠의 자국을 다시 사용해 중복 누적을 막는다.
        int32 Count=0;
        for(FGripPrint& P:Prints) if(P.Band==Band)
        {
            if(P.ReleaseAt>=0.){P.ReleaseAt=-1.;P.Born=Now;}
            ++Count;
        }
        const int32 Desired=StageCounts[Band];
        while(Count<Desired) AddStagePrint(Band,Count++);
    }
}
void UWHBansheeRainVisionWidget::AddStagePrint(int32 Band,int32 Index)
{
    const double Now=GetWorld()?GetWorld()->GetTimeSeconds():0.;
    const int32 Count=FMath::Max(1,StageCounts[Band]);
    const float Angle=2.f*PI*(Index+.35f*Band)/Count+FMath::FRandRange(-.16f,.16f);
    const float Radius=(Band==0?HandprintStyle.OuterRadius:Band==1?HandprintStyle.MiddleRadius:HandprintStyle.InnerRadius)+FMath::FRandRange(-.035f,.035f);
    FGripPrint P;P.Band=Band;
    P.Center={.5f+.5f*Radius*FMath::Cos(Angle),.5f+.5f*Radius*FMath::Sin(Angle)};
    P.Angle=FMath::RadiansToDegrees(Angle)-90.f+FMath::FRandRange(-42.f,42.f);
    P.Height=Band==0?FMath::FRandRange(.23f,.31f):Band==1?FMath::FRandRange(.20f,.26f):FMath::FRandRange(.17f,.23f);
    P.Opacity=FMath::FRandRange(.45f,.90f);P.bMirror=FMath::RandBool();P.Seed=FMath::Rand();
    P.Born=Now+Index*.035;Prints.Add(P);
}
int32 UWHBansheeRainVisionWidget::GetPrintCount() const
{
    const double Now=GetWorld()?GetWorld()->GetTimeSeconds():0.;int32 Count=0;
    for(const FGripPrint& P:Prints) if(P.ReleaseAt<0.||Now<P.ReleaseAt+P.ReleaseDuration) ++Count;
    return Count;
}
float UWHBansheeRainVisionWidget::GetReleaseProgress() const
{
    if(VignetteReleaseAt<0.||!GetWorld())return 0.f;
    return FMath::Clamp(static_cast<float>((GetWorld()->GetTimeSeconds()-VignetteReleaseAt)/VignetteReleaseDuration),0.f,1.f);
}
void UWHBansheeRainVisionWidget::SetRelease(double ServerStarted,float Duration,double ServerNow)
{
    if(ServerStarted==LastServerRelease)return;
    LastServerRelease=ServerStarted;
    if(ServerStarted<0.){VignetteReleaseAt=-1.;return;}
    const double Now=GetWorld()?GetWorld()->GetTimeSeconds():0.;
    VignetteReleaseAt=Now-FMath::Max(0.,ServerNow-ServerStarted);VignetteReleaseDuration=FMath::Max(.01f,Duration);
    // 안쪽 띠부터 중간, 가장자리 순서로 흩어진다. 재까지 3초 안에 사라진다.
    int32 Pending=0;for(const FGripPrint& P:Prints) if(P.ReleaseAt<0.)++Pending;
    int32 Rank=0;
    for(int32 I=Prints.Num()-1;I>=0;--I) if(Prints[I].ReleaseAt<0.)
    {
        Prints[I].ReleaseAt=VignetteReleaseAt;Prints[I].ReleaseDuration=VignetteReleaseDuration;
        Prints[I].ReleaseOrder=(2-Prints[I].Band)*.5f;++Rank;
    }
}
