#include "WHBansheeCursedRain.h"
#include "ProceduralMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWave.h"
#include "WH/Monster/Boss/Lich/Skills/WHLichOrb.h"
#include "WHBansheeRainDebuff.h"
#include "WHBansheePullComponent.h"
#include "WHBansheeRainLegWrap.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

UWHBansheeCursedRainComponent::UWHBansheeCursedRainComponent()
{
    RainClass = AWHBansheeCursedRain::StaticClass();
}
bool UWHBansheeCursedRainComponent::CanCast(const AWHMonsterCharacterBase* M, const AActor* T) const
{
    return CastMontage && CanTargetForCast(M,T);
}

bool UWHBansheeCursedRainComponent::CanTargetForCast(const AWHMonsterCharacterBase* M, const AActor* T) const
{
    if (!bEnabled || !M || M->IsDead() || !IsValid(T) || !RainClass
        || ActiveRain.IsValid() || M->GetWorld()->GetTimeSeconds() < NextCastTime) return false;
    const auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(T);
    if (!ASC || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return false;
    if (FVector::Dist2D(M->GetActorLocation(), T->GetActorLocation()) > CastRange) return false;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BansheeRainCast), false, M); Q.AddIgnoredActor(T);
    return !M->GetWorld()->LineTraceTestByChannel(M->GetActorLocation(), T->GetActorLocation(), ECC_Visibility, Q);
}

AWHBansheeCursedRain* UWHBansheeCursedRainComponent::SpawnAtTarget(AWHMonsterCharacterBase* M, AActor* T, float HandPullSpeed)
{
    auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(T);
    if (!IsValid(M) || !RainClass || ActiveRain.IsValid() || !IsValid(T) || M->IsDead() || !M->HasAuthority() || !ASC
        || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return nullptr;
    // 발동 순간의 발밑을 정하고 이후 고정한다. 캐릭터 위를 바닥으로 잘못 잡지 않도록 제외한다.
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BansheeRainFloor),false,M);
    for (TActorIterator<ACharacter> It(GetWorld());It;++It) Q.AddIgnoredActor(*It);
    FHitResult Hit; const FVector L=T->GetActorLocation();
    if (!GetWorld()->LineTraceSingleByChannel(Hit,L,L-FVector(0,0,2500),ECC_Visibility,Q) || Hit.ImpactNormal.Z<.5f) return nullptr;
    const FTransform X(FRotator::ZeroRotator,Hit.ImpactPoint);
    auto* Rain=GetWorld()->SpawnActorDeferred<AWHBansheeCursedRain>(RainClass,X,M,M,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Rain) return nullptr;
    Rain->Initialize(this, HandPullSpeed); UGameplayStatics::FinishSpawningActor(Rain,X);
    ActiveRain=Rain;
    return Rain;
}

AWHBansheeCursedRain::AWHBansheeCursedRain()
{
    bReplicates = true; bAlwaysRelevant = true; PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("RainRoot")));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Ground(TEXT("/Game/WH/Monster/VFX/Banshee/CursedRain/M_CursedRain_Ground.M_CursedRain_Ground"));
    static ConstructorHelpers::FObjectFinder<USoundWave> RainBed(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_RainBed"));
    static ConstructorHelpers::FObjectFinder<USoundWave> HandCatch(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_HandCatch"));
    RainBedAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("BlackRainAmbience"));
    RainBedAudio->SetupAttachment(GetRootComponent());
    RainBedAudio->bAutoActivate = false;
    RainBedAudio->bAllowSpatialization = false;
    RainBedAudio->SetSound(RainBed.Object);
    HandCatchSound = HandCatch.Object;
    static ConstructorHelpers::FObjectFinder<USoundWave> StepL(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_MarshStepL"));
    static ConstructorHelpers::FObjectFinder<USoundWave> StepR(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_MarshStepR"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Splash(TEXT("/Game/WH/Monster/VFX/Lich/BlackRain/M_MarshFootSplash"));
    SplashMaterial = Splash.Object;
    WadingSounds = {StepL.Object, StepR.Object};
    auto Add = [&](const FString& Name, UMaterialInterface* Material, FVector Location, FRotator Rotation, FVector Scale)
    {
        auto* C = CreateDefaultSubobject<UStaticMeshComponent>(*Name);
        C->SetupAttachment(GetRootComponent()); C->SetStaticMesh(Plane.Object); C->SetMaterial(0, Material);
        C->SetRelativeLocation(Location); C->SetRelativeRotation(Rotation); C->SetRelativeScale3D(Scale);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetGenerateOverlapEvents(false);
        C->SetCanEverAffectNavigation(false); C->SetCastShadow(false); C->SetVisibility(false);
        Visuals.Add(C);
    };
    Add(TEXT("Ground"), Ground.Object, FVector(0,0,2), FRotator::ZeroRotator, FVector(8,8,1));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> HandMesh(TEXT("/Game/WH/Monster/VFX/Banshee/CursedRain/SM_CursedRain_Hand3D.SM_CursedRain_Hand3D"));
    FRandomStream VisualRandom(71291);
    for (int32 I=0; I<16; ++I)
    {
        const FString N = FString::Printf(TEXT("MI_CursedRain_Hand_%02d"),I);
        ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(*(TEXT("/Game/WH/Monster/VFX/Banshee/CursedRain/")+N+TEXT(".")+N));
        // 평면 실루엣 대신 작은 입체 손을 쓴다. 각 팔의 크기·방향을 다르게 하고 재질에서 유연하게 휘게 한다.
        const float Angle=I*2.399963f+VisualRandom.FRandRange(-.22f,.22f);
        const float R=65.f+270.f*FMath::Sqrt((I+.5f)/16.f);
        const float Size=VisualRandom.FRandRange(.78f,1.08f);
        Add(FString::Printf(TEXT("Hand_%02d"),I),Mat.Object,FVector(R*FMath::Cos(Angle),R*FMath::Sin(Angle),2),FRotator(0,VisualRandom.FRandRange(0,360),0),FVector(Size));
        Visuals.Last()->SetStaticMesh(HandMesh.Object);
        Visuals.Last()->SetBoundsScale(3.f);
    }
    for (int32 I=0; I<9; ++I)
    {
        const FString N = FString::Printf(TEXT("MI_CursedRain_Drops_%02d"),I);
        ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(*(TEXT("/Game/WH/Monster/VFX/Banshee/CursedRain/")+N+TEXT(".")+N));
        const float Y=(I-4)*78.f, Width=2*FMath::Sqrt(390.f*390.f-Y*Y);
        Add(FString::Printf(TEXT("Rain_%02d"),I),Mat.Object,FVector(0,Y,215),FRotator(0,VisualRandom.FRandRange(-24.f,24.f),90),FVector(Width/100,4.2f,1));
    }
}
void AWHBansheeCursedRain::Initialize(const UWHBansheeCursedRainComponent* S, float HandPullSpeed)
{
    FirstHandPullSpeed = FMath::Max(0.f, HandPullSpeed);
    Radius=FMath::Max(50.f,S->Radius); Duration=FMath::Max(1.f,S->Duration);
    MaxGraspArms=FMath::Clamp(S->MaxGraspArms,2,16); GraspArmInterval=FMath::Max(.2f,S->GraspArmInterval);
    ExtraBodyGraspArms=FMath::Clamp(S->ExtraBodyGraspArms,0,4);
    HandprintStyle=S->HandprintStyle.Clamped();
    HandprintCounts=FIntVector(FMath::Clamp(S->OuterHandprintCount,0,16),FMath::Clamp(S->MiddleHandprintCount,0,16),FMath::Clamp(S->InnerHandprintCount,0,16));
    bBlockJump=S->bBlockJump;VisionDarkness=S->VisionDarkness;
    SlowPerAdditionalArm=S->SlowPerAdditionalArm;MaxMoveSlowPercent=S->MaxMoveSlowPercent;
    MoveSlowPercent=S->MoveSlowPercent;DamageTakenIncreasePercent=S->DamageTakenIncreasePercent;DebuffLingerDuration=S->DebuffLingerDuration;
    MaxGroundHeightDifference=FMath::Max(0.f,S->MaxGroundHeightDifference); CheckInterval=FMath::Max(.05f,S->TargetCheckInterval);
    const auto* GS=GetWorld()->GetGameState(); StartedAt=GS?GS->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
}
void AWHBansheeCursedRain::BeginPlay()
{
    Super::BeginPlay();
    bLichRainAudio = GetNetMode() != NM_DedicatedServer && GetOwner() && GetOwner()->FindComponentByClass<UWHLichOrbCast>();

    if (bLichRainAudio && UsesLocalRainVisuals()) Visuals[0]->AddLocalOffset(FVector(0,0,5));
    if (UsesLocalRainVisuals() && GetNetMode()!=NM_DedicatedServer)
        for (const auto& C : Visuals) Materials.Add(C->CreateDynamicMaterialInstance(0));
    if (bLichRainAudio && Materials.IsValidIndex(0) && Materials[0])
        Materials[0]->SetScalarParameterValue(TEXT("Opacity"), 1.38f);
}
void AWHBansheeCursedRain::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (StartedAt<0.) return;
    auto* M=Cast<AWHMonsterCharacterBase>(GetOwner());
    const auto* GS=GetWorld()->GetGameState();
    const double Now=GS?GS->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
    const float Age=FMath::Max(0.f,float(Now-StartedAt));
    const bool bDropsFalling = AreDropsFalling(Age);
    if (bLichRainAudio)
    {
        if (const APawn* Listener = UGameplayStatics::GetPlayerPawn(this, 0))
        {
            const float Distance = FVector::Dist2D(Listener->GetActorLocation(), GetActorLocation());
            const float RangeGain = 1.f - FMath::SmoothStep(Radius, Radius + 900.f, Distance);
            const float Gain = .30f * RangeGain;
            if (bDropsFalling && Gain > .001f)
            {
                RainBedAudio->SetVolumeMultiplier(Gain);
                if (!RainBedAudio->IsPlaying()) RainBedAudio->Play();
            }
            else if (RainBedAudio->IsPlaying()) RainBedAudio->Stop();
        }
    }
    if (HasAuthority() && (!M || M->IsDead() || Age>=Duration)) { Destroy(); return; }
    // 수평 반경만 변경하고 비 높이·손 높이는 유지한다. 바닥 원도 같은 배율을 사용한다.
    if (UsesLocalRainVisuals())
    {
        SetActorScale3D(FVector(Radius/400.f,Radius/400.f,1.f));
        for (const auto& C : Visuals) C->SetVisibility(bDropsFalling);
        for (const auto& MID : Materials) if (MID)
        {
            MID->SetScalarParameterValue(TEXT("EffectAge"),Age);
            MID->SetScalarParameterValue(TEXT("CycleDuration"),Duration);
            MID->SetScalarParameterValue(TEXT("Loop"),0.f);
        }
    }
    if (GetNetMode()!=NM_DedicatedServer && Now>=NextVisualCheck) { NextVisualCheck=Now+.1; UpdateLegWraps(); if (bLichRainAudio) UpdateWadingSteps(); }
    if (SplashMesh) RenderFootSplashes();
    if (HasAuthority() && Now>=NextCheck) { NextCheck=Now+CheckInterval; UpdateTargets(); }
}
FVector AWHBansheeCursedRain::ConstrainHandAnchor(const FVector& Anchor, const FVector& Feet) const
{
    const FVector Center=GetActorLocation();
    const FVector Delta=(Anchor-Center)*FVector(1,1,0);
    return Delta.Size()>Radius-10.f ? Center+Delta.GetSafeNormal()*(Radius-10.f) : Anchor;
}
bool AWHBansheeCursedRain::IsTargetInRange(ACharacter* T) const
{
    if (!IsValid(T) || T==GetOwner()) return false;
    auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(T);
    if (!ASC || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return false;
    const FVector Foot=T->GetActorLocation()-FVector(0,0,T->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    if (FVector::DistSquared2D(Foot,GetActorLocation())>FMath::Square(Radius)
        || FMath::Abs(Foot.Z-GetActorLocation().Z)>MaxGroundHeightDifference) return false;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(BansheeRainTarget),false,this); Q.AddIgnoredActor(T); Q.AddIgnoredActor(GetOwner());
    return !GetWorld()->LineTraceTestByChannel(GetActorLocation()+FVector(0,0,60),Foot+FVector(0,0,60),ECC_Visibility,Q);
}
float UWHBansheeCursedRainComponent::CalculateArmSlow(float Seconds,float Interval,int32 LegLimit,int32 BodyLimit,float Base,float PerArm,float Maximum)
{
    const int32 Steps=FMath::FloorToInt(FMath::Max(0.f,Seconds)/FMath::Max(.2f,Interval));
    // 다리 팔은 한 개, 상체 팔은 첫 두 묶음에서 두 개씩 늘어나는 기존 연출과 맞춘다.
    const int32 Added=FMath::Min(FMath::Max(0,LegLimit-2),Steps)+FMath::Min(FMath::Clamp(BodyLimit,0,4),2*Steps);
    return FMath::Clamp(Base+Added*FMath::Max(0.f,PerArm),0.f,FMath::Clamp(Maximum,0.f,95.f));
}
void AWHBansheeCursedRain::UpdateTargets()
{
    TSet<TWeakObjectPtr<ACharacter>> Current;
    for (TActorIterator<ACharacter> It(GetWorld());It;++It) if (IsTargetInRange(*It)) Current.Add(*It);
    for (const auto& T : Targets) if (!Current.Contains(T) && T.IsValid()) { if (FirstHandPullSpeed > 0.f) UWHBansheePullComponent::ReleaseHand(T.Get(), this); UWHBansheeRainDebuffComponent::Leave(T.Get(),this); OnTargetExited.Broadcast(T.Get()); }
    for(auto It=TargetEnteredAt.CreateIterator();It;++It) if(!Current.Contains(It.Key())) It.RemoveCurrent();
    for (const auto& T : Current)
    {
        if (!Targets.Contains(T))
        {
            const double Entered = GetWorld()->GetTimeSeconds();
            TargetEnteredAt.Add(T, Entered);
            if (FirstHandPullSpeed > 0.f && T->IsPlayerControlled())
                UWHBansheePullComponent::RegisterHand(T.Get(), this, Entered + GraspArmInterval);
            OnTargetEntered.Broadcast(T.Get());
        }
        const float Slow=UWHBansheeCursedRainComponent::CalculateArmSlow(GetWorld()->GetTimeSeconds()-TargetEnteredAt.FindChecked(T),GraspArmInterval,MaxGraspArms,ExtraBodyGraspArms,MoveSlowPercent,SlowPerAdditionalArm,MaxMoveSlowPercent);
        // 감속이 강해지는 팔 추가 주기와 손자국 단계를 함께 올린다. BP 주기를 바꿔도 같은 시점에 적용된다.
        const int32 Stage=FMath::Clamp(1+FMath::FloorToInt((GetWorld()->GetTimeSeconds()-TargetEnteredAt.FindChecked(T))/FMath::Max(.2f,GraspArmInterval)),1,3);
        UWHBansheeRainDebuffComponent::Apply(T.Get(),this,Slow,DamageTakenIncreasePercent,DebuffLingerDuration,bBlockJump,VisionDarkness,Stage,HandprintCounts,HandprintStyle);
        OnTargetPulse.Broadcast(T.Get());
    }
    Targets=MoveTemp(Current);
}
void AWHBansheeCursedRain::EndPlay(const EEndPlayReason::Type Reason)
{
    // 시간 종료·시전자 사망·시전 취소 때 남은 효과를 회수할 수 있도록 이탈 알림을 보낸다.
    if (HasAuthority()) for (const auto& T : Targets) if (T.IsValid()) { if (FirstHandPullSpeed > 0.f) UWHBansheePullComponent::ReleaseHand(T.Get(), this); UWHBansheeRainDebuffComponent::Leave(T.Get(),this); OnTargetExited.Broadcast(T.Get()); }
    RainBedAudio->Stop();
    Targets.Empty();TargetEnteredAt.Empty(); Super::EndPlay(Reason);
}
void AWHBansheeCursedRain::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHBansheeCursedRain,FirstHandPullSpeed);
    DOREPLIFETIME(AWHBansheeCursedRain,Radius); DOREPLIFETIME(AWHBansheeCursedRain,Duration); DOREPLIFETIME(AWHBansheeCursedRain,StartedAt);
    DOREPLIFETIME(AWHBansheeCursedRain,MaxGraspArms); DOREPLIFETIME(AWHBansheeCursedRain,GraspArmInterval); DOREPLIFETIME(AWHBansheeCursedRain,ExtraBodyGraspArms);
}

// 각 화면에서 본 위치를 따라가는 연출만 만든다. 전용 서버에는 메시를 만들지 않는다.
bool AWHBansheeCursedRain::IsWrapLifetimeActive() const
{
    if (IsActorBeingDestroyed()||StartedAt<0.) return false;
    const auto* GS=GetWorld()->GetGameState();
    const double Now=GS?GS->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
    return Now-StartedAt<Duration;
}
bool AWHBansheeCursedRain::IsLegWrapActiveFor(ACharacter* T) const
{
    return IsWrapLifetimeActive()&&IsValid(T)&&T->IsPlayerControlled()&&IsTargetInRange(T);
}
float AWHBansheeCursedRain::WadingSurfaceZ() const
{
    return Visuals[0]->GetComponentLocation().Z;
}

void AWHBansheeCursedRain::StartFootSplash(ACharacter* Player)
{
    if (!SplashMaterial) return;
    if (!SplashMesh)
    {
        SplashMesh = NewObject<UProceduralMeshComponent>(this, TEXT("MarshFootSplashes"));
        SplashMesh->SetupAttachment(GetRootComponent());
        SplashMesh->SetAbsolute(false, true, true);
        SplashMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        SplashMesh->SetCanEverAffectNavigation(false);
        SplashMesh->SetCastShadow(false);
        SplashMesh->TranslucencySortPriority = 4;
        SplashMesh->RegisterComponent();
    }
    const bool Left = NextWadingSound == 0;
    FVector Foot = Player->GetActorLocation() + Player->GetActorRightVector() * (Left ? -12.f : 12.f);
    const FName FootNames[] = {Left ? TEXT("foot_l") : TEXT("foot_r"), Left ? TEXT("J_Bip_L_Foot") : TEXT("J_Bip_R_Foot"),
        Left ? TEXT("LeftFoot") : TEXT("RightFoot")};
    for (const FName Bone : FootNames)
    {
        if (Player->GetMesh()->DoesSocketExist(Bone))
        {
            Foot = Player->GetMesh()->GetSocketLocation(Bone);
            break;
        }
    }
    Foot.Z = WadingSurfaceZ() + 0.7f;
    FFootSplash& Step = FootSplashes[NextSplash];
    Step.Position = SplashMesh->GetComponentTransform().InverseTransformPosition(Foot);
    Step.Start = GetWorld()->GetTimeSeconds();
    Step.Angle = FMath::FRandRange(0.f, 2.f * PI);
    Step.Strength = FMath::GetMappedRangeValueClamped(FVector2D(120,600), FVector2D(0.85,1.25), Player->GetVelocity().Size2D());
    NextSplash = (NextSplash + 1) % UE_ARRAY_COUNT(FootSplashes);
}

void AWHBansheeCursedRain::RenderFootSplashes()
{
    constexpr int Segments = 28;
    constexpr float RippleDuration = .60f;
    for (int Slot = 0; Slot < UE_ARRAY_COUNT(FootSplashes); ++Slot)
    {
        auto& Step = FootSplashes[Slot];
        if (Step.Start < 0.) continue;
        const float T = (GetWorld()->GetTimeSeconds() - Step.Start) / RippleDuration;
        if (T >= 1.f)
        {
            Step.Start = -1.;
            SplashMesh->SetMeshSectionVisible(Slot, false);
            continue;
        }
        TArray<FVector> Points;
        TArray<FLinearColor> Colors;
        TArray<int32> Indices;
        const bool Create = !SplashMesh->GetProcMeshSection(Slot);
        const float RippleRadius = (4.f + 25.f * (1.f - FMath::Square(1.f-T))) * Step.Strength;
        for (int I = 0; I < Segments; ++I)
        {
            const float A = 2.f * PI * I / Segments;
            const float R = RippleRadius * (1.f + .045f * FMath::Sin(3.f*A + Step.Angle));
            for (int Edge = 0; Edge < 3; ++Edge)
            {
                const float D = R + (Edge-1) * 1.8f;
                Points.Add(Step.Position + FVector(FMath::Cos(A)*D, FMath::Sin(A)*D, 0));
                Colors.Add(FLinearColor(.27f,.20f,.33f, Edge==1 ? .74f*(1.f-T) : 0.f));
            }
            if (Create)
                for (int Edge = 0; Edge < 2; ++Edge)
                {
                    const int A0 = I*3+Edge, B0 = ((I+1)%Segments)*3+Edge;
                    Indices.Append({A0,B0,A0+1,B0,B0+1,A0+1});
                }
        }
        for (int I = 0; I < 5; ++I)
        {
            const float A = Step.Angle + 2.4f * I;
            const float Flight = FMath::Min(1.f,T / (.37f+.045f*I));
            const FVector Direction(FMath::Cos(A),FMath::Sin(A),0);
            const FVector Center = Step.Position + (Direction*(4.f+Flight*(11.f+I)) +
                FVector::UpVector*(4.f*Flight*(1.f-Flight)*(7.f+I))) * Step.Strength;
            const float Size = (1.f - Flight*Flight) * (1.4f+.15f*I);
            const FVector Side(-Direction.Y,Direction.X,0);
            const int Base = Points.Num();
            for (const FVector& Offset : {FVector::UpVector*2.2,Direction,Side,-Direction,-Side,-FVector::UpVector*1.4})
            {
                Points.Add(Center+Offset*Size);
                Colors.Add(Offset.Z>0 ? FLinearColor(.41f,.33f,.46f,.87f) : FLinearColor(.075f,.043f,.10f,.88f));
            }
            if (Create)
                for (int J=0; J<4; ++J)
                {
                    const int P=Base+1+J, Q=Base+1+(J+1)%4;
                    Indices.Append({Base,P,Q,Base+5,Q,P});
                }
        }
        if (Create)
        {
            SplashMesh->CreateMeshSection_LinearColor(Slot,Points,Indices,{},{},Colors,{},false);
            SplashMesh->SetMaterial(Slot,SplashMaterial);
        }
        else SplashMesh->UpdateMeshSection_LinearColor(Slot,Points,{},{},Colors,{});
        SplashMesh->SetMeshSectionVisible(Slot,true);
    }
}

void AWHBansheeCursedRain::UpdateWadingSteps()
{
    ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
    if (!Player || !Player->GetCharacterMovement()->IsMovingOnGround() ||
        Player->GetCharacterMovement()->GetCurrentAcceleration().IsNearlyZero() || !IsLegWrapActiveFor(Player))
    {
        WadingPlayer.Reset();
        WadingDistance = 0.f;
        return;
    }

    const FVector Here = Player->GetActorLocation();
    if (WadingPlayer.Get() == Player)
    {
        const float Travel = FVector::Dist2D(Here, PreviousWadingLocation);
        // Ignore teleports; ordinary strides are measured in horizontal centimetres.
        if (Travel > 150.f) WadingDistance = 0.f;
        else WadingDistance += Travel;
        const float Stride = FMath::GetMappedRangeValueClamped(
            FVector2D(120.f, 600.f), FVector2D(55.f, 138.f), Player->GetVelocity().Size2D());
        if (WadingDistance >= Stride && WadingSounds.IsValidIndex(NextWadingSound))
        {
            WadingDistance = FMath::Fmod(WadingDistance, Stride);
            UGameplayStatics::SpawnSound2D(this, WadingSounds[NextWadingSound], .46f);
            StartFootSplash(Player);
            NextWadingSound = (NextWadingSound + 1) % WadingSounds.Num();
        }
    }
    PreviousWadingLocation = Here;
    WadingPlayer = Player;
}

void AWHBansheeCursedRain::UpdateLegWraps()
{
    for(auto It=LegWraps.CreateIterator();It;++It) if (!It.Key().IsValid()||!It.Value().IsValid()||It.Value()->IsReleasing()) It.RemoveCurrent();
    for(TActorIterator<ACharacter> It(GetWorld());It;++It)
    {
        ACharacter* Character=*It;
        if (!IsLegWrapActiveFor(Character)||LegWraps.Contains(Character)) continue;
        if (FirstHandPullSpeed > 0.f && !UWHBansheePullComponent::FindHand(Character, this)) continue;
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        P.ObjectFlags|=RF_Transient;
        auto* Wrap=GetWorld()->SpawnActor<AWHBansheeRainLegWrap>(P);
        if (Wrap && Wrap->Initialize(this,Character))
        {
            LegWraps.Add(Character,Wrap);
            if (bLichRainAudio && Character->IsLocallyControlled())
                UGameplayStatics::PlaySound2D(this, HandCatchSound, .75f, .84f);
        }
        else if (Wrap) Wrap->Destroy();
    }
}
