#include "WHLichBeamDuel.h"
#include "WHLichRainFinale.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "WH/Interaction/WHVerticalSlidingDoor.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "Camera/CameraComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"
#include "Components/AudioComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Camera/PlayerCameraManager.h"
#include "TimerManager.h"
#include "GameFramework/Character.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "WH/PCG/WHRoomComponent.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Blueprint/GameViewportSubsystem.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Containers/Ticker.h"

// Fade the viewport hosts so bindings and individual HUD elements keep their own visibility.
class FDuelHudMask : public TSharedFromThis<FDuelHudMask>
{
public:
    void Begin(APlayerController& PC)
    {
        Owner = &PC;
        if (auto* Viewport = UGameViewportSubsystem::Get(PC.GetWorld()))
            Viewport->OnWidgetAdded.AddSP(AsShared(), &FDuelHudMask::Track);
        TArray<UUserWidget*> Roots;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&PC, Roots, UUserWidget::StaticClass(), true);
        for (auto* Root : Roots) Track(Root, nullptr);
    }

    ~FDuelHudMask() { SetAlpha(1.f); }

    void FollowWhiteout(APlayerCameraManager& Camera)
    {
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
            [Mask=AsShared(), WeakCamera=TWeakObjectPtr<APlayerCameraManager>(&Camera)](float)
            {
                const auto* Cam = WeakCamera.Get();
                if (!Cam || !Mask->Owner.IsValid() || !Cam->bEnableFading) return false;
                Mask->SetAlpha(1.f - FMath::Clamp(Cam->FadeAmount, 0.f, 1.f));
                return Cam->FadeAmount > 0.f;
            }));
    }

private:
    void Track(UWidget* Widget, ULocalPlayer* Player)
    {
        const auto* Root = Cast<UUserWidget>(Widget);
        if (!Owner.IsValid() || !Root || Root->GetWorld() != Owner->GetWorld()) return;
        if (Player ? Player != Owner->GetLocalPlayer() : Root->GetOwningPlayer() != Owner.Get()) return;
        const auto Slate = Root->GetCachedWidget();
        const auto Host = Slate ? Slate->GetParentWidget() : nullptr;
        if (!Host || Host->GetType() != FName(TEXT("SConstraintCanvas"))) return;
        const float Original = Host->GetRenderOpacity();
        Hosts.Emplace(Host, Original);
        Host->SetRenderOpacity(Original * Alpha);
    }

    void SetAlpha(float Value)
    {
        Alpha = Value;
        for (const auto& Entry : Hosts)
            if (auto Host = Entry.Key.Pin()) Host->SetRenderOpacity(Entry.Value * Alpha);
    }

    TWeakObjectPtr<APlayerController> Owner;
    TArray<TPair<TWeakPtr<SWidget>, float>> Hosts;
    float Alpha = 0.f;
};

AWHLichBeamDuel::AWHLichBeamDuel()
{
    bReplicates = true;
    bOnlyRelevantToOwner = true;
    static ConstructorHelpers::FObjectFinder<USoundWave> Impact(TEXT("/Game/WH/Monster/Audio/Champion/SW_ChampionGroundImpact"));
    PalmImpactSound = Impact.Object;
    GetCameraComponent()->SetAspectRatio(16.f/9.f);
    GetCameraComponent()->SetConstraintAspectRatio(false);
    SetReplicateMovement(false);
    PrimaryActorTick.bCanEverTick = true;
}

namespace
{
FGameplayTagContainer DuelMovementAbilities()
{
    FGameplayTagContainer Tags;
    Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Movement.Dodge")));
    Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Movement.Dash")));
    return Tags;
}
}

void AWHLichBeamDuel::LockParticipant(ACharacter& Player, APlayerController& Controller)
{
    if (LockedController.IsValid()) return;
    LockedController = &Controller;
    Controller.SetIgnoreMoveInput(true);
    if (auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(&Player))
    {
        LockedAbilities = ASC;
        const FGameplayTagContainer MovementTags = DuelMovementAbilities();
        ASC->BlockAbilitiesWithTags(MovementTags);
        ASC->CancelAbilities(&MovementTags);
    }
    Player.ConsumeMovementInputVector();
    auto* Movement = Player.GetCharacterMovement();
    Movement->StopMovementImmediately();
    Movement->ClearAccumulatedForces();
    // Tick after the player so its own facing (e.g. a running attack's turn) cannot override ours.
    AddTickPrerequisiteActor(&Player);
    FaceLich(Player);
    if (HasAuthority())
    {
        LockedMovement = Movement;
        PreviousMode = Movement->MovementMode;
        PreviousCustomMode = Movement->CustomMovementMode;
        Movement->DisableMovement();
        Player.ForceNetUpdate();
    }
}

void AWHLichBeamDuel::FaceLich(ACharacter& Player) const
{
    // The owning client keeps its own rotation, so both the server and that client turn here;
    // other clients receive the replicated result.
    if (!Finale || !Finale->GetOwner()) return;
    const FVector ToLich = (Finale->GetOwner()->GetActorLocation() - Player.GetActorLocation()).GetSafeNormal2D();
    if (!ToLich.IsNearlyZero()) Player.SetActorRotation(FRotator(0.f, ToLich.Rotation().Yaw, 0.f));
}

void AWHLichBeamDuel::ServerTap_Implementation()
{
    const auto* PC = Cast<APlayerController>(GetOwner());
    const double Now = GetWorld()->GetTimeSeconds();
    if (!PC || !Finale || !Finale->AcceptsDuelInput(this, PC->GetPawn()) ||
        Taps >= Required || Now - LastTap < .075) return;
    LastTap = Now;
    ++Taps;
    if (Taps == Required) Finale->CommitCounterVictory(this);
    ForceNetUpdate();
}

void AWHLichBeamDuel::DecayTaps(float Dt)
{
    // A completed duel is already committed and must not slip back.
    if (!HasAuthority() || Taps == 0 || Taps >= Required || GetWorld()->GetTimeSeconds() - LastTap < DecayDelay)
    {
        DecayCarry = 0.f;
        return;
    }
    DecayCarry += DecayTapsPerSecond * Dt;
    const int32 Lost = FMath::Min<int32>(Taps, FMath::FloorToInt32(DecayCarry));
    if (Lost <= 0) return;
    DecayCarry -= Lost;
    Taps -= Lost;
    ForceNetUpdate();
}

void AWHLichBeamDuel::Tick(float Dt)
{
    Super::Tick(Dt);
    auto* PC = Cast<APlayerController>(GetOwner());
    // Hold the clash facing for the whole duel on the server and the owning client.
    if (PC && LockedController.IsValid() && !bDefeated && !bReturnedFromWall && PC->GetCharacter())
        FaceLich(*PC->GetCharacter());
    if (!PC || !PC->IsLocalController() || !PC->GetPawn() || !Finale || !Finale->GetOwner()) return;
    if (!HasAuthority() && PC->GetCharacter() && Finale->CounterCaster == PC->GetCharacter())
        LockParticipant(*PC->GetCharacter(), *PC);
    if (bReturnedFromWall) return;
    if (bDefeated)
    {
        UpdateDefeatView(*PC);
        return;
    }
    if (Finale->HasCounterWallImpact() && PC->PlayerCameraManager)
    {
        constexpr float FlashIn=.46f;
        const double Now=GetWorld()->GetTimeSeconds();
        if (WhiteoutStart<0.)
        {
            WhiteoutStart=Now;
            PC->PlayerCameraManager->StartCameraFade(0.f,1.f,FlashIn,FLinearColor::White,false,true);
        }
        else if (Now-WhiteoutStart>=FlashIn+.18f)
        {
            for (const auto& Wall : HiddenWalls) PC->HiddenPrimitiveComponents.Remove(Wall);
            HiddenWalls.Reset();
            PC->SetViewTarget(PreviousView.IsValid() ? PreviousView.Get() : PC->GetPawn());
            // Hold full white until the server has staged the defeated boss and ended the duel.
            bReturnedFromWall=true;
            return;
        }
    }
    const FVector Player = PC->GetPawn()->GetActorLocation(), Boss = Finale->GetOwner()->GetActorLocation();
    const FVector Axis = (Boss-Player).GetSafeNormal2D(), Side(-Axis.Y, Axis.X, 0);
    // Each early percent moves the lens a little. The final tap finishes the rise at the same limited speed.
    const float RiseTarget=FMath::SmoothStep(.40f, .72f, float(Taps) / Required);
    ViewProgress=FMath::FInterpConstantTo(ViewProgress,RiseTarget,Dt,.47f);
    const float Rise=ViewProgress;
    const float ShotAge=Finale->DuelShotAge();
    // Stay close until the pressure front stops at the hand. The first impact
    // overshoots the braced position, then the camera rebounds once and settles.
    const float ImpactAge = ShotAge - AWHLichRainFinale::BraceEnd;
    if (!bPalmImpactPlayed && ImpactAge >= 0.f)
    {
        bPalmImpactPlayed = true;
        if (PalmImpactSound && ImpactAge < .25f)
            UGameplayStatics::PlaySound2D(this, PalmImpactSound, .90f, .82f);
    }
    const float Strike = FMath::SmoothStep(0.f, .13f, ImpactAge);
    const float SpringBack = FMath::SmoothStep(.13f, .29f, ImpactAge);
    const float Settle = FMath::SmoothStep(.29f, .43f, ImpactAge);
    const float Recoil = 114.f * Strike - 30.f * SpringBack + 7.f * Settle;
    const float Kick = Strike - 1.22f * SpringBack + .22f * Settle;
    const float CounterBlend = FMath::SmoothStep(.34f, .71f, ImpactAge);
    const int32 NewTaps = FMath::Max(0, int32(Taps) - int32(LastCameraTaps));
    LastCameraTaps = Taps;
    TapImpulse = FMath::Min(12.f, TapImpulse + 8.f * NewTaps);
    const float DollyTarget = CounterBlend * (3.8f * Taps + TapImpulse);
    ClickDolly = FMath::Lerp(ClickDolly, DollyTarget, 1.f - FMath::Exp(-Dt / .14f));
    TapImpulse *= FMath::Exp(-Dt / .18f);
    const FVector Pivot = Player + FVector::UpVector*16.f;
    const FVector Cam=Pivot-Axis*(182.f+112.f*Rise)+Side*(90.f+195.f*Rise)
        +FVector::UpVector*(37.f+4.f*Rise) + (-Axis*.90f + Side*.435f)*(Recoil-ClickDolly);
    const FVector Chest=Player+FVector::UpVector*32.f;
    constexpr float Lens=70.f;
    const float TanHalf=FMath::Tan(FMath::DegreesToRadians(Lens*.5f));
    const FVector ToChest=Chest-Cam;
    const float Yaw=ToChest.Rotation().Yaw+FMath::RadiansToDegrees(FMath::Atan(.46f*TanHalf));
    const float Depth=FVector::DotProduct(ToChest,FRotator(0,Yaw,0).Vector());
    const float Pitch=FMath::RadiansToDegrees(FMath::Atan2(ToChest.Z,Depth)+
        FMath::Atan((.30f-.34f*Rise)*TanHalf/(16.f/9.f)));
    // Begin the dolly as the second foot takes weight; it continues through the
    // input-gated pause, then finishes with the third plant.
    const float Stride = Finale->DuelStrideClock(ShotAge);
    const float SecondPlant = Finale->SecondStepAge >= 0.f
        ? FMath::SmoothStep(.65f, 1.40f, ShotAge-Finale->SecondStepAge) : 0.f;
    const float ShoulderBlend = .48f*SecondPlant + .52f*FMath::SmoothStep(2.f,2.84f,Stride);
    const FVector ShoulderEye = Chest - Axis*122.f + Side*122.f + FVector::UpVector*34.f;
    const FQuat ShoulderLook = FQuat::Slerp((Chest-ShoulderEye).Rotation().Quaternion(),
        ((Boss+FVector::UpVector*24.f)-ShoulderEye).Rotation().Quaternion(),.49f);
    const FQuat WideLook = FRotator(Pitch+2.4f*Kick,Yaw,1.35f*Kick).Quaternion();
    SetActorLocationAndRotation(FMath::Lerp(Cam,ShoulderEye,ShoulderBlend),
        FQuat::Slerp(WideLook,ShoulderLook,ShoulderBlend));
    const float ShotLens=FMath::Lerp(Lens,63.f,ShoulderBlend);
    GetCameraComponent()->SetFieldOfView(ShotLens);
    const float WonAge=Finale->CounterAge();
    if (WonAge>=AWHLichRainFinale::BeamFollowStart)
    {
        if (!bFollowingBeam)
        {
            FollowStart=GetActorTransform();
            bFollowingBeam=true;
        }
        const float Travel=FMath::SmoothStep(AWHLichRainFinale::BeamFollowStart,AWHLichRainFinale::BeamImpactTime,WonAge);
        const FVector Target=Finale->GetBeamClashPoint();
        const FVector RailEnd=Boss-Axis*210.f+Side*495.f+FVector::UpVector*65.f;
        const FVector Desired=FMath::Lerp(FollowStart.GetLocation(),RailEnd,Travel)+Side*60.f*FMath::Sin(PI*Travel);
        const FVector RailEye=Desired;
        const FQuat Look=(Target-RailEye).Rotation().Quaternion();
        SetActorLocationAndRotation(RailEye,FQuat::Slerp(FollowStart.GetRotation(),Look,FMath::SmoothStep(AWHLichRainFinale::BeamFollowStart,AWHLichRainFinale::BeamImpactTime,WonAge)));
        GetCameraComponent()->SetFieldOfView(FMath::Lerp(ShotLens,65.f,Travel));
    }
    const float Track=FMath::SmoothStep(AWHLichRainFinale::BeamFollowStart,AWHLichRainFinale::BeamImpactTime,WonAge);
    // Keep the struck wall visible while removing foreground occluders.
    const FVector ViewSubject=FMath::Lerp(Chest,Finale->GetBeamClashPoint(),Track);
    const FVector Sightline=ViewSubject-GetActorLocation();
    const float StopShort=WonAge>=AWHLichRainFinale::BeamImpactTime ? FMath::Min(350.f,float(Sightline.Size()*.35)) : 0.f;
    UpdateWallVisibility(*PC,ViewSubject-Sightline.GetSafeNormal()*StopShort,GetActorLocation());
    if (!PreviousView.IsValid())
    {
        PreviousView = PC->GetViewTarget();
        HudMask = MakeShared<FDuelHudMask>();
        HudMask->Begin(*PC);
        if (auto* Input = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
        {
            DuelInput = NewObject<UInputMappingContext>(this);
            auto* Click = NewObject<UInputAction>(DuelInput);
            Click->bConsumeInput = true;
            DuelInput->MapKey(Click,EKeys::LeftMouseButton);
            Input->AddMappingContext(DuelInput,MAX_int32);
        }
        bMouseDown = PC->IsInputKeyDown(EKeys::LeftMouseButton);
        PC->SetViewTargetWithBlend(this,.12f,VTBlend_EaseInOut,2.f);
        if (auto* Viewport = GetWorld()->GetGameViewport(); Viewport && PC->GetLocalPlayer())
        {
            static const FSlateRoundedBoxBrush Mouse(FLinearColor(.018f,.018f,.022f,.98f), 9.f,
                FLinearColor(.95f,.91f,.84f), 2.f);
            static const FSlateRoundedBoxBrush Button(FLinearColor::White, FVector4(7.f,0.f,0.f,2.f));
            static const FSlateRoundedBoxBrush Plate(FLinearColor(.014f,.012f,.018f,.90f), 7.f);
            constexpr float PromptWidth = 148.f;
            Overlay = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Bottom)
                .Padding(0,0,0,126)
            [
                SNew(SBox).WidthOverride(PromptWidth).HeightOverride(46.f)
                [
                    SNew(SOverlay)
                    + SOverlay::Slot()[SNew(SImage).Image(&Plate)]
                    + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(5,0,0,0)
                    [
                        SNew(SBox).WidthOverride(27.f).HeightOverride(38.f)
                        [
                            SNew(SOverlay)
                            + SOverlay::Slot()[SNew(SImage).Image(&Mouse)]
                            + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(2,2,0,0)
                            [
                                SNew(SBox).WidthOverride(11.f).HeightOverride(16.f)
                                [SNew(SImage).Image(&Button).ColorAndOpacity_Lambda([this]
                                {
                                    const float Pulse = .74f + .26f*FMath::Cos(GetWorld()->GetTimeSeconds()*9.f);
                                    return FSlateColor(bMouseDown ? FLinearColor(1.f,.46f,.055f) :
                                        FLinearColor(Pulse,.19f*Pulse,.006f));
                                })]
                            ]
                        ]
                    ]
                    + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(39,0,0,0)
                    [SNew(STextBlock).Text(NSLOCTEXT("WHLichDuel","TapRepeatedly","연타"))
                        .Font(FCoreStyle::GetDefaultFontStyle("Bold",19)).ColorAndOpacity(FLinearColor(1.f,.42f,.055f))]
                    + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0,0,6,0)
                    [SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",16)).Text_Lambda([this]
                    {
                        return FText::AsPercent(ProgressPercent()*.01);
                    })]
                ]
            ];
            Overlay->SetVisibility(EVisibility::Collapsed);
            Viewport->AddViewportWidgetForPlayer(PC->GetLocalPlayer(),Overlay.ToSharedRef(),150);
        }
    }
    if (Overlay)
    {
        const bool bPrompt = ShotAge >= AWHLichRainFinale::BraceEnd && !Finale->HasReleasedCounter();
        const EVisibility Visibility = bPrompt ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
        if (Overlay->GetVisibility() != Visibility)
        {
            Overlay->SetVisibility(Visibility);
            UE_LOG(LogTemp, Verbose, TEXT("Beam clash click prompt visible=%d shot age=%.2f"), bPrompt, ShotAge);
        }
    }
    const bool bDown = PC->IsInputKeyDown(EKeys::LeftMouseButton);
    if ((!bMouseDown && bDown) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Left)) ServerTap();
    bMouseDown = bDown;
}

void AWHLichBeamDuel::BeginDefeatView(const FVector& Origin, const FVector& Hit, float Seconds)
{
    if (!HasAuthority() || bDefeated) return;
    bDefeated = true;
    DefeatOrigin = Origin;
    DefeatHit = Hit;
    SetLifeSpan(FMath::Max(.5f, Seconds));
    ForceNetUpdate();
}

void AWHLichBeamDuel::UpdateDefeatView(APlayerController& Controller)
{
    // The duel camera was never taken; the normal view already shows the player.
    if (!PreviousView.IsValid() || !Controller.GetPawn()) return;
    if (Overlay && Overlay->GetVisibility() != EVisibility::Collapsed) Overlay->SetVisibility(EVisibility::Collapsed);
    const double Now = GetWorld()->GetTimeSeconds();
    const FVector Player = Controller.GetPawn()->GetActorLocation();
    FVector Axis = (FVector(DefeatHit) - FVector(DefeatOrigin)).GetSafeNormal2D();
    if (Axis.IsNearlyZero()) Axis = Controller.GetPawn()->GetActorForwardVector().GetSafeNormal2D();
    const FVector Side(-Axis.Y, Axis.X, 0.f);
    if (DefeatSeenAt < 0.)
    {
        DefeatSeenAt = Now;
        DefeatFrom = GetActorTransform();
        DefeatFromLens = GetCameraComponent()->FieldOfView;
        // Swing out on the side the shoulder camera already favours.
        DefeatSide = FVector::DotProduct(GetActorLocation() - Player, Side) >= 0.f ? 1.f : -1.f;
    }
    // Frame the player and the struck surface behind them from beside the beam line.
    constexpr float Lens = 70.f;
    const float Span = FMath::Min(float(FVector::Dist2D(Player, FVector(DefeatHit))), 1400.f);
    const FVector Focus = Player + Axis * (Span * .5f) + FVector::UpVector * 40.f;
    const float TanHalf = FMath::Tan(FMath::DegreesToRadians(Lens * .5f));
    const float Distance = FMath::Clamp(Span * .5f / TanHalf * 1.25f + 250.f, 420.f, 1300.f);
    const FVector Eye = Focus + Side * (DefeatSide * Distance) - Axis * (Distance * .15f) + FVector::UpVector * 110.f;
    const float Swing = FMath::SmoothStep(0.f, .45f, float(Now - DefeatSeenAt));
    SetActorLocationAndRotation(FMath::Lerp(DefeatFrom.GetLocation(), Eye, Swing),
        FQuat::Slerp(DefeatFrom.GetRotation(), (Focus - Eye).Rotation().Quaternion(), Swing));
    GetCameraComponent()->SetFieldOfView(FMath::Lerp(DefeatFromLens, Lens, Swing));
    // Same rule as the victory shot: clear foreground walls but keep the struck one.
    const FVector Sightline = Focus - GetActorLocation();
    const float StopShort = FMath::Min(350.f, float(Sightline.Size() * .35));
    UpdateWallVisibility(Controller, Focus - Sightline.GetSafeNormal() * StopShort, GetActorLocation());
}

void AWHLichBeamDuel::UpdateWallVisibility(APlayerController& Controller, const FVector& Subject, const FVector& Eye)
{
    WallViewOwner=&Controller;
    TSet<TWeakObjectPtr<UPrimitiveComponent>> Blockers;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(LichDuelOcclusion),false,Controller.GetPawn());
    Query.AddIgnoredActor(Finale->GetOwner());
    Query.AddIgnoredActor(this);
    for (const float Height : {-55.f,0.f,45.f})
    {
        FHitResult Hit;
        for (int32 Layer=0; Layer<12 && GetWorld()->SweepSingleByChannel(Hit,
            Subject+FVector::UpVector*Height,Eye,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(10.f),Query); ++Layer)
        {
            auto* Component=Hit.GetComponent();
            if (!Component) break;
            Query.AddIgnoredComponent(Component);
            const auto* Mesh=Cast<UStaticMeshComponent>(Component);
            if (!Mesh || !Mesh->GetStaticMesh()) continue;
            const FString Name=Mesh->GetStaticMesh()->GetName();
            const auto* Instances=Cast<UInstancedStaticMeshComponent>(Mesh);
            if (Instances && Instances->GetInstanceCount()>1) continue;
            const bool bDoorPanel=Mesh->GetOwner()->IsA<AWHVerticalSlidingDoor>() && Mesh->GetFName()==TEXT("DoorMesh");
            const bool bWall=bDoorPanel || Name.Contains(TEXT("Wall")) || Name.Contains(TEXT("Pillar")) ||
                Name.Contains(TEXT("Column")) || Name.Contains(TEXT("Door")) || Name.Contains(TEXT("Arch"));
            if (bWall) Blockers.Add(Component);
        }
    }
    // The village entrance also uses floor slabs rotated upright, including panels
    // with no camera collision. Select them by shape and placement in the shot.
    if (!bCachedRoomPanels)
    {
        bCachedRoomPanels = true;
        for (TActorIterator<AActor> Room(GetWorld()); Room; ++Room)
        {
            if (!Room->FindComponentByClass<UWHRoomComponent>()) continue;
            TInlineComponentArray<UStaticMeshComponent*> Meshes(*Room);
            for (UStaticMeshComponent* Mesh : Meshes)
            {
                if (!Mesh->GetStaticMesh() || Mesh->IsA<UInstancedStaticMeshComponent>()) continue;
                const FVector Half = Mesh->Bounds.BoxExtent;
                const bool bVerticalSlab = Half.Z > 110.f && FMath::Min(Half.X, Half.Y) < Half.Z * .42f;
                if (bVerticalSlab && FVector::DistSquared(Mesh->Bounds.Origin, Subject) < FMath::Square(4000.f))
                    RoomWallPanels.Add(Mesh);
            }
        }
    }
    const FVector Forward = GetActorForwardVector();
    const FVector Right = GetActorRightVector();
    const float Distance = FMath::Max(0.f, FVector::DotProduct(Subject-Eye, Forward));
    for (const auto& WeakPanel : RoomWallPanels)
    {
        UStaticMeshComponent* Panel = WeakPanel.Get();
        if (!Panel) continue;
        const FBox Bounds = Panel->Bounds.GetBox().ExpandBy(4.f);
        for (const float Across : {-.55f, -.30f, 0.f, .30f, .55f})
        {
            const FVector End = Eye + (Forward + Right * Across) * Distance;
            if (Bounds.IsInsideOrOn(Eye) || FMath::LineBoxIntersection(Bounds, Eye, End, End-Eye))
            {
                Blockers.Add(Panel);
                break;
            }
        }
    }
    for (auto It=HiddenWalls.CreateIterator(); It; ++It)
        if (!Blockers.Contains(*It))
        {
            Controller.HiddenPrimitiveComponents.Remove(*It);
            It.RemoveCurrent();
        }
    for (const auto& Wall : Blockers)
        if (!Controller.HiddenPrimitiveComponents.Contains(Wall))
        {
            Controller.HiddenPrimitiveComponents.Add(Wall);
            HiddenWalls.Add(Wall);
            UE_LOG(LogTemp,Verbose,TEXT("Beam duel view hides %s"),*GetNameSafe(Wall.Get()));
        }
}

void AWHLichBeamDuel::EndPlay(const EEndPlayReason::Type Reason)
{
    if (auto* PC = Cast<APlayerController>(GetOwner()); PC && PC->IsLocalController())
    {
        if (WhiteoutStart>=0. && PC->PlayerCameraManager)
        {
            if (bReturnedFromWall)
            {
                auto* Camera=PC->PlayerCameraManager.Get();
                FTimerHandle Settle;
                GetWorldTimerManager().SetTimer(Settle,FTimerDelegate::CreateWeakLambda(Camera,[Camera, Mask=HudMask]()
                {
                    Camera->StartCameraFade(1.f,0.f,1.15f,FLinearColor::White);
                    if (Mask) Mask->FollowWhiteout(*Camera);
                }),.30f,false);
            }
            else PC->PlayerCameraManager->StopCameraFade();
        }
        if (DuelInput)
            if (auto* Input = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
                Input->RemoveMappingContext(DuelInput);
        if (auto* V=GetWorld()->GetGameViewport(); V && Overlay && PC->GetLocalPlayer())
            V->RemoveViewportWidgetForPlayer(PC->GetLocalPlayer(),Overlay.ToSharedRef());
        if (PreviousView.IsValid() && PC->GetViewTarget()==this)
            PC->SetViewTargetWithBlend(PreviousView.Get(),.25f);
    }
    HudMask.Reset();
    if (auto* Controller = LockedController.Get()) Controller->SetIgnoreMoveInput(false);
    if (auto* ASC = LockedAbilities.Get()) ASC->UnBlockAbilitiesWithTags(DuelMovementAbilities());
    if (auto* Movement = LockedMovement.Get(); Movement && Movement->MovementMode == MOVE_None)
    {
        Movement->SetMovementMode(static_cast<EMovementMode>(PreviousMode), PreviousCustomMode);
        Movement->GetOwner()->ForceNetUpdate();
    }
    if (auto* Controller=WallViewOwner.Get())
        for (const auto& Wall : HiddenWalls) Controller->HiddenPrimitiveComponents.Remove(Wall);
    HiddenWalls.Reset();
    Super::EndPlay(Reason);
}

void AWHLichBeamDuel::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHLichBeamDuel,Finale);
    DOREPLIFETIME(AWHLichBeamDuel,Taps);
    DOREPLIFETIME(AWHLichBeamDuel,bDefeated);
    DOREPLIFETIME(AWHLichBeamDuel,DefeatOrigin);
    DOREPLIFETIME(AWHLichBeamDuel,DefeatHit);
}
