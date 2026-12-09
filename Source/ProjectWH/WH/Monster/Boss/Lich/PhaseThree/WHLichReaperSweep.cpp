#include "WHReaperCrescentFan.h"
#include "WH/Monster/Audio/WHMonsterAudioComponent.h"
#include "WH/Monster/Boss/Lich/Skills/WHLichFingerFlick.h"
#include "WHReaperGreatCrescent.h"
#include "Components/BoxComponent.h"
#include "WH/Monster/Boss/Shared/WHChampionArena.h"
#include "WH/Monster/Boss/Lich/AI/WHLichCombatAI.h"
#include "WH/Monster/Boss/Lich/Movement/WHLichFacing.h"
#include "WHLichReaperTrail.h"
#include "WHLichReaperStrikeTiming.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/PCG/RoomTraps/WHTrapDamageEffect.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/CapsuleComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "TimerManager.h"

namespace
{
    // Register the middle of the cutting edge to the target during the downswing.
    constexpr int32 ContactFrame = 52;
    constexpr int32 ContactEdgePoint = 2;
    constexpr float ClipEnd = 3.5f;
    // Finish the off-hand pickup before the boss takes flight with the raised scythe.
    constexpr float LiftStart = 0.77f;
    constexpr float SweepRate = 1.55f;
    constexpr float SweepRecoveryRate = 1.f;
    constexpr float CutEnd = WHLichReaperStrikeTiming::LastFrame / WHLichReaperStrikeTiming::SampleRate;
    constexpr float CutSeconds = CutEnd / SweepRate;
    constexpr float RecoverySeconds = (ClipEnd - CutEnd) / SweepRecoveryRate;
    constexpr float ReaperSweepDuration = CutSeconds + RecoverySeconds;
    constexpr float FlightFrames = ClipEnd * WHLichReaperStrikeTiming::SampleRate;
    constexpr float Pass = ContactFrame / FlightFrames;
    constexpr double SweepCompleted = -2.;
    const FVector CuttingEdge[][5] = {
#include "ReaperBladePath.inl"
    };
    // The charged clip holds its gathered pose for 30 frames before this blade path.
    constexpr int32 ChargeFirst = 74, ChargeRelease = 102, ChargeLast = 98;
    // Prop1 blade hub sampled on the horizontal slash stop pose, frame 102 at 60 Hz.
    const FVector ChargeReleaseHub(-314.17423, 4058.48076, 2744.47152);
    const FVector ChargeEdge[][5] = {
#include "ReaperChargeSlashPath.inl"
    };
    static_assert(UE_ARRAY_COUNT(ChargeEdge)==ChargeLast-ChargeFirst+1);
    constexpr int32 FallFirst = 25, FallContact = 34, FallLast = 41;
    const FVector FallEdge[][5] = {
#include "ReaperFallingSlashPath.inl"
    };
    static_assert(UE_ARRAY_COUNT(FallEdge) == FallLast - FallFirst + 1);
    constexpr float ClosePlayRate = 1.f;
    constexpr int32 CloseFirst = 23;
    constexpr int32 CloseLast = 32;
    const FVector CloseEdge[][5] = {
#include "ReaperCloseSlashPath.inl"
    };
    static_assert(UE_ARRAY_COUNT(CloseEdge) == CloseLast - CloseFirst + 1);
    static_assert(UE_ARRAY_COUNT(CuttingEdge) == WHLichReaperStrikeTiming::LastFrame - WHLichReaperStrikeTiming::FirstFrame + 1);

    float ClipPosition(float Elapsed)
    {
        return Elapsed <= CutSeconds ? FMath::Max(0.f, Elapsed) * SweepRate
            : CutEnd + (Elapsed - CutSeconds) * SweepRecoveryRate;
    }
}

FTransform UWHLichCombatAI::SweepPose(float Alpha) const
{
    constexpr float HalfPass = CutEnd / ClipEnd - Pass;
    constexpr float Start = Pass - HalfPass;
    constexpr float End = Pass + HalfPass;
    constexpr float CoilYaw = 12.f;
    const float Advance = FMath::Max(100.f, SweepWidth);
    const float Progress = 2.f * FMath::SmoothStep(Start, End, Alpha) - 1.f;
    const FVector Flight = Advance * (.50f * SweepHeading - .72f * SweepSide);
    // Wind up above the line of attack, descend into contact, then glide clear.
    const float Height = FMath::Square(Progress) * (Progress < 0.f ? 285.f : 30.f);
    FVector Position = SweepPass + Flight * Progress + FVector::UpVector * Height;
    float Yaw = PassYaw - CoilYaw * Progress;
    if (Alpha < Start)
    {
        const float Approach = FMath::SmoothStep(LiftStart / ClipEnd, Start, Alpha);
        Position = FMath::Lerp(SweepOrigin, Position, Approach)
            + FVector::UpVector * (28.f * FMath::Sin(PI * Approach));
        Yaw = InitialSweepYaw + FMath::FindDeltaAngleDegrees(InitialSweepYaw, Yaw) * Approach;
    }
    else if (Alpha > End && Target.IsValid())
    {
        // Progress has reached one. Hold the final cut position while recovering.
        const FVector ToPlayer = (Target->GetActorLocation() - Position).GetSafeNormal2D();
        if (!ToPlayer.IsNearlyZero())
        {
            const float FacingYaw = SweepHeading.Rotation().Yaw - CoilYaw;
            Yaw += FMath::FindDeltaAngleDegrees(FacingYaw, ToPlayer.Rotation().Yaw)
                * FMath::SmoothStep(End, .96f, Alpha);
        }
    }
    return FTransform(FRotator(0.f, Yaw, 0.f), Position);
}

FVector UWHLichCombatAI::BladePoint(int32 Frame,int32 Point,const FTransform& Pose,bool bCloseSlash) const
{
    if (ChargeCue > 0.) return Pose.TransformPosition(SweepMeshLocal.TransformPosition(ChargeEdge[Frame-ChargeFirst][Point]));
    if (FallingCue > 0.) return Pose.TransformPosition(SweepMeshLocal.TransformPosition(FallEdge[Frame-FallFirst][Point]));
    return Pose.TransformPosition(SweepMeshLocal.TransformPosition(bCloseSlash ? CloseEdge[Frame-CloseFirst][Point] : CuttingEdge[Frame-WHLichReaperStrikeTiming::FirstFrame][Point]));
}

bool UWHLichCombatAI::BeginSweep(APawn& Victim)
{
    auto* Boss=CastChecked<AWHMonsterCharacterBase>(GetOwner());
    if (!bReaperForm || IsChangingPhase() || !SweepAnimation || !ReaperMesh || SweepStart>=0.) return false;
    SweepOrigin=Boss->GetActorLocation();
    SweepHeading=(Victim.GetActorLocation()-SweepOrigin).GetSafeNormal2D();
    if (SweepHeading.IsNearlyZero()) SweepHeading=WHLichFacing::Forward(*Boss);
    SweepSide=FVector::CrossProduct(FVector::UpVector,SweepHeading);
    InitialSweepYaw=Boss->GetActorRotation().Yaw;
    PassYaw=InitialSweepYaw+FMath::FindDeltaAngleDegrees(WHLichFacing::Forward(*Boss).Rotation().Yaw,SweepHeading.Rotation().Yaw);
    InitSweepMeshLocal();
    SweepPass=Victim.GetActorLocation()+FVector::UpVector*45.f-BladePoint(ContactFrame,ContactEdgePoint,FTransform(FRotator(0,PassYaw,0)));
    if (const auto* Character = Cast<ACharacter>(&Victim))
    {
        const double FloorZ = Character->GetActorLocation().Z - Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        SweepPass.Z = FMath::Max(SweepPass.Z, FloorZ + Boss->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 12.);
    }
    const UCapsuleComponent* Capsule = Boss->GetCapsuleComponent();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ReaperSweepClearance), false, Boss);
    Query.AddIgnoredActor(&Victim);
    FCollisionResponseParams Environment(ECR_Ignore);
    for (const ECollisionChannel Channel : {ECC_WorldStatic, ECC_WorldDynamic})
        Environment.CollisionResponse.SetResponse(Channel, Capsule->GetCollisionResponseToChannel(Channel));
    const auto Blocked = [&](const FVector& From, const FVector& To, const FCollisionShape& Shape)
    {
        return GetWorld()->SweepTestByChannel(From, To, FQuat::Identity, Capsule->GetCollisionObjectType(),
            Shape, Query, Environment);
    };
    static const FVector WindupEdge[][5] = {
#include "ReaperWindupBladePath.inl"
    };
    static_assert(UE_ARRAY_COUNT(WindupEdge)*2 == WHLichReaperStrikeTiming::FirstFrame);
    FVector PreviousCenter = SweepOrigin;
    FVector PreviousEdge[5];
    const FCollisionShape Body = Capsule->GetCollisionShape();
    const FCollisionShape Blade = FCollisionShape::MakeSphere(6.f);
    for (int32 Frame = 0; Frame <= WHLichReaperStrikeTiming::LastFrame;
         Frame += Frame < WHLichReaperStrikeTiming::FirstFrame ? 2 : 1)
    {
        const FTransform Pose = SweepPose(Frame / FlightFrames);
        const FVector Center = Pose.GetLocation();
        bool bObstructed = Blocked(PreviousCenter, Center, Body);
        for (int32 Point = 0; Point < 5 && !bObstructed; ++Point)
        {
            const FVector Edge = Frame < WHLichReaperStrikeTiming::FirstFrame
                ? Pose.TransformPosition(SweepMeshLocal.TransformPosition(WindupEdge[Frame/2][Point]))
                : BladePoint(Frame, Point, Pose);
            bObstructed = (Frame && Blocked(PreviousEdge[Point], Edge, Blade))
                || (Point && Blocked(PreviousEdge[Point-1], Edge, Blade));
            PreviousEdge[Point] = Edge;
        }
        if (bObstructed)
        {
            NextSweep = GetWorld()->GetTimeSeconds() + 0.5;
            return false;
        }
        PreviousCenter = Center;
    }
    // Players can move away once the approach starts. Only solid scenery stops the flight.
    Boss->GetCharacterMovement()->StopMovementImmediately();
    SweepHits.Reset();
    LastSweepFrame=WHLichReaperStrikeTiming::FirstFrame-1;
    SweepStart=GetWorld()->GetTimeSeconds();
    OnRep_SweepStart();
    Boss->ForceNetUpdate();
    return true;
}

void UWHLichCombatAI::OnRep_SweepStart()
{
    if (SweepTrail.IsValid()) SweepTrail->DestroyComponent();
    SweepTrail.Reset();
    if (!ReaperVisual) return;
    if (ChargeCue != 0. && SweepStart >= 0.) { OnRep_ChargeCue(); return; }
    if (FallingCue != 0. && SweepStart >= 0.) { OnRep_FallingCue(); return; }
    if (FollowCue != 0. && SweepStart >= 0.) { OnRep_FollowCue(); return; }
    if (SweepStart == SweepCompleted && SweepAnimation && ReaperVisual->GetSingleNodeInstance() &&
        ReaperVisual->GetSingleNodeInstance()->GetCurrentAsset() == SweepAnimation)
    {
        // The attack can hand off here. Only play the recovery if the same clip still owns the mesh.
        const float Position = FMath::Max(ClipEnd, ReaperVisual->GetPosition());
        const float Tail = SweepAnimation->GetPlayLength() - Position;
        if (Tail > KINDA_SMALL_NUMBER)
        {
            ReaperVisual->SetPosition(Position, false);
            FTimerHandle RecoveryTimer;
            GetWorld()->GetTimerManager().SetTimer(RecoveryTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
            {
                const auto* Instance = ReaperVisual ? ReaperVisual->GetSingleNodeInstance() : nullptr;
                if (SweepStart == SweepCompleted && Instance && Instance->GetAnimationAsset() == SweepAnimation)
                {
                    ReaperVisual->PlayAnimation(ReaperIdle, true);
                }
            }), Tail / SweepRecoveryRate, false);
            return;
        }
    }
    const auto* State=GetWorld()->GetGameState();
    const float Age=(State?State->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds())-SweepStart;
    if (SweepStart<0. || Age>=ReaperSweepDuration) { ReaperVisual->PlayAnimation(ReaperIdle,true); return; }
    ReaperVisual->PlayAnimation(SweepAnimation,false);
    ReaperVisual->SetPlayRate(Age < CutSeconds ? SweepRate : SweepRecoveryRate);
    const float Position = ClipPosition(Age);
    ReaperVisual->SetPosition(Position,false);
    if (Age < CutSeconds)
    {
        FTimerHandle RateTimer;
        GetWorld()->GetTimerManager().SetTimer(RateTimer, FTimerDelegate::CreateWeakLambda(this, [this, Start=SweepStart]()
        {
            const auto* Instance = ReaperVisual ? ReaperVisual->GetSingleNodeInstance() : nullptr;
            if (SweepStart == Start && Instance && Instance->GetAnimationAsset() == SweepAnimation)
                ReaperVisual->SetPlayRate(SweepRecoveryRate);
        }), CutSeconds - Age, false);
    }
    if (GetNetMode() != NM_DedicatedServer && SweepAnimation)
    {
        UWHLichReaperTrail* Trail = NewObject<UWHLichReaperTrail>(GetOwner());
        SweepTrail = Trail;
        Trail->Start(*ReaperVisual, *SweepAnimation, Position,
            WHLichReaperStrikeTiming::FirstFrame / WHLichReaperStrikeTiming::SampleRate, CutEnd);
    }
}

void UWHLichCombatAI::EndSweep(bool bCompleted)
{
    CloseGazeTarget = nullptr;
    const bool bCharged = ChargeCue != 0.;
    if (bCharged) NextCharge=GetWorld()->GetTimeSeconds()+ChargeCooldown;
    ChargeCue=0.;
    FallingCue = 0.;
    FollowCue = 0.;
    SweepStart = bCompleted ? SweepCompleted : -1.;
    if (!bCharged && !bRearSlash) NextSweep=GetWorld()->GetTimeSeconds()+FMath::Max(0.f,SweepCooldown);
    bRearSlash=false;
    OnRep_SweepStart();
    GetOwner()->ForceNetUpdate();
}

void UWHLichCombatAI::UpdateSweep()
{
    auto* Boss=CastChecked<AWHMonsterCharacterBase>(GetOwner());
    if (Boss->IsDead() || !Boss->GetController()) { EndSweep(); return; }
    if (ChargeCue != 0.) { UpdateChargedSlash(); return; }
    if (FallingCue != 0.) { UpdateFalling(); return; }
    if (FollowCue != 0.) { UpdateFollow(); return; }
    const float Alpha=FMath::Min(ClipPosition(GetWorld()->GetTimeSeconds()-SweepStart)/ClipEnd,1.f);
    const FTransform Pose=SweepPose(Alpha);
    FHitResult Hit;
    FRotator Rotation = Pose.Rotator();
    if (Alpha > CutEnd / ClipEnd)
    {
        // Keep the turn in place smooth even when the target changes direction.
        constexpr float TurnDegreesPerSecond = 240.f;
        Rotation.Yaw = FMath::FixedTurn(Boss->GetActorRotation().Yaw, Rotation.Yaw,
            TurnDegreesPerSecond * GetWorld()->GetDeltaSeconds());
    }
    Boss->SetActorLocationAndRotation(Pose.GetLocation(),Rotation,true,&Hit);
    if (Hit.bBlockingHit && Hit.GetActor()!=Target.Get()) { EndSweep(); return; }
    const int32 Latest=FMath::Min(WHLichReaperStrikeTiming::LastFrame,FMath::FloorToInt(Alpha*FlightFrames));
    for (int32 Frame=LastSweepFrame+1;Frame<=Latest;++Frame)
    {
        const FTransform Sample=SweepPose(Frame/FlightFrames);
        const int32 Previous=FMath::Max(WHLichReaperStrikeTiming::FirstFrame,Frame-1);
        const FTransform PrevPose=SweepPose(Previous/FlightFrames);
        HitSweepFrame(Frame, Previous, Sample, PrevPose, SweepDamage);
    }
    LastSweepFrame=FMath::Max(LastSweepFrame,Latest);
    if ((CloseSlash || RisingCut) && Target.IsValid() && Alpha*FlightFrames >= 68.f)
    {
        FollowCue=GetWorld()->GetTimeSeconds();
        if (!CloseSlash || (RisingCut && FVector::Dist2D(Boss->GetActorLocation(),Target->GetActorLocation()) > RisingCutRange + Target->GetSimpleCollisionRadius()))
            FollowCue=-FollowCue;
        if (FollowCue>0.) PlanCloseSlash(*Target.Get());
        LastSweepFrame=FollowCue>0. ? CloseFirst-1 : 64;
        bWaveReleased=false;
        SweepHits.Reset();
        OnRep_FollowCue();
        Boss->ForceNetUpdate();
    }
    else if (Alpha>=1.f) EndSweep(true);
}



void UWHLichCombatAI::HitSweepFrame(int32 Frame,int32 Previous,const FTransform& Sample,const FTransform& PrevPose,float Damage,bool bCloseSlash)
{
        for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
        {
            ACharacter* P=It->Get()?Cast<ACharacter>(It->Get()->GetPawn()):nullptr;
            if (!P || SweepHits.Contains(P)) continue;
            const UCapsuleComponent* Capsule=P->GetCapsuleComponent();
            const float Radius=Capsule->GetScaledCapsuleRadius();
            const FVector Center=Capsule->GetComponentLocation();
            const FVector Half=Capsule->GetUpVector()*(Capsule->GetScaledCapsuleHalfHeight()-Radius);
            bool Contact=false;
            for (int32 K=0;K<5 && !Contact;++K)
            {
                const FVector End=BladePoint(Frame,K,Sample,bCloseSlash);
                for (const FVector& Begin : {BladePoint(Previous,K,PrevPose,bCloseSlash),BladePoint(Frame,FMath::Max(0,K-1),Sample,bCloseSlash)})
                {
                    FVector A,B;
                    FMath::SegmentDistToSegmentSafe(Begin,End,Center-Half,Center+Half,A,B);
                    if (FVector::DistSquared(A,B)<=FMath::Square(Radius+5.f)) { Contact=true; break; }
                }
            }
            if (!Contact) continue;
            auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(P);
            if (!ASC || FWHCombatStatics::IsInvulnerable(ASC) || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"))) ||
                ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) continue;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(ReaperBlade),false,GetOwner());
            Query.AddIgnoredActor(P);
            if (GetWorld()->LineTraceTestByChannel(Sample.GetLocation(),Center,ECC_Visibility,Query)) continue;
            auto Context=ASC->MakeEffectContext(); Context.AddInstigator(GetOwner(),GetOwner());
            FGameplayEffectSpec Spec(GetDefault<UWHTrapDamageEffect>(),Context,1.f);
            Spec.SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Trap.Damage")),Damage);
            ASC->ApplyGameplayEffectSpecToSelf(Spec);
            SweepHits.Add(P);
        }
}

void UWHLichCombatAI::OnRep_FollowCue()
{
    if (FallingCue != 0.) return;
    UAnimSequence* Clip=FollowCue>0. ? CloseSlash.Get() : RisingCut.Get();
    if (!ReaperVisual || !Clip || FollowCue == 0. || SweepStart<0.) return;
    if (SweepTrail.IsValid()) SweepTrail->DestroyComponent();
    const auto* GS=GetWorld()->GetGameState();
    const float Age=FMath::Max(0.,(GS?GS->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds())-FMath::Abs(FollowCue));
    ReaperVisual->PlayAnimation(Clip,false);
    const float RateForClip = FollowCue>0. ? ClosePlayRate : 1.f;
    ReaperVisual->SetPlayRate(RateForClip);
    const float Position = FMath::Min(Age*RateForClip,Clip->GetPlayLength());
    ReaperVisual->SetPosition(Position,false);
    if (FollowCue > 0. && Position < CloseLast/60.f && GetNetMode() != NM_DedicatedServer)
    {
        auto* Trail = NewObject<UWHLichReaperTrail>(GetOwner());
        SweepTrail = Trail;
        Trail->Start(*ReaperVisual, *Clip, Position, CloseFirst/60.f, CloseLast/60.f);
    }
}

void UWHLichCombatAI::PlanCloseSlash(APawn& Victim)
{
    const auto* Boss = CastChecked<AWHMonsterCharacterBase>(GetOwner());
    CloseGazeTarget = &Victim;
    FollowOrigin = FTransform(Boss->GetActorRotation(), Boss->GetActorLocation());
    const FVector TowardTarget = (Victim.GetActorLocation() - FollowOrigin.GetLocation()).GetSafeNormal2D();
    const FVector Aim = Victim.GetActorLocation() + FVector::UpVector * 38.f + TowardTarget * 22.f;
    const float Heading = (Aim - FollowOrigin.GetLocation()).Rotation().Yaw;
    float MinCenterZ = -BIG_NUMBER;
    if (const ACharacter* Character = Cast<ACharacter>(&Victim))
        MinCenterZ = Victim.GetActorLocation().Z - Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
            + Boss->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 3.f;
    const FVector MeshForward = SweepMeshLocal.GetRotation().RotateVector(FVector(-.09584575,.99539620,0.f));
    const FRotator Facing(0.f, Heading - MeshForward.Rotation().Yaw, 0.f);
    float BestCost = MAX_flt;
    // Register the inner cutting edge during the downswing. Commit once so a player can evade.
    for (int32 Frame = 26; Frame <= 28; ++Frame)
    {
        const FVector Edge = BladePoint(Frame, 1, FTransform::Identity, true);
        const FVector Offset = Aim - Facing.RotateVector(Edge) - FollowOrigin.GetLocation();
        FVector Destination = FollowOrigin.GetLocation() + Offset.GetClampedToMaxSize(240.f);
        const float BelowFloor = FMath::Max(0.f, MinCenterZ - float(Destination.Z));
        Destination.Z = FMath::Max(double(MinCenterZ), Destination.Z);
        const float Cost = Offset.SizeSquared() + FMath::Square(Offset.Z) + 9.f*FMath::Square(BelowFloor);
        if (Cost < BestCost)
        {
            BestCost = Cost;
            FollowContactFrame = Frame;
            FollowPose = FTransform(Facing, Destination);
        }
    }
}

void UWHLichCombatAI::UpdateFollow()
{
    auto* Boss=CastChecked<AWHMonsterCharacterBase>(GetOwner());
    APawn* Victim=Target.Get();
    if (!Victim || IsChangingPhase()) {EndSweep();return;}
    const FVector Center=Boss->GetActorLocation();
    const float Age=GetWorld()->GetTimeSeconds()-FMath::Abs(FollowCue);
    const bool bClose=FollowCue>0.;

    const float ClipTime = bClose ? Age*ClosePlayRate : Age;
    if (bClose)
    {
        const float TurnAlpha = FMath::SmoothStep(0.f, 1.f, ClipTime / (CloseFirst/60.f));
        const float Advance = FMath::SmoothStep(.09f, FollowContactFrame/60.f, ClipTime);
        const FQuat Rotation = FQuat::Slerp(FollowOrigin.GetRotation(), FollowPose.GetRotation(), TurnAlpha);
        const FVector Location = FMath::Lerp(FollowOrigin.GetLocation(), FollowPose.GetLocation(), Advance);
        FHitResult Hit;
        Boss->SetActorLocationAndRotation(Location, Rotation, true, &Hit);
        if (Hit.bBlockingHit && Hit.GetActor()!=Victim) { EndSweep(); return; }
    }
    else if (!bWaveReleased)
    {
        const FVector Axis=BladePoint(52,2,FTransform::Identity);
        const float Aim=(Victim->GetActorLocation()-Center).Rotation().Yaw-Axis.Rotation().Yaw;
        FRotator R=Boss->GetActorRotation();
        constexpr float TurnSpeed = 360.f;
        R.Yaw=FMath::FixedTurn(R.Yaw,Aim,GetWorld()->GetDeltaSeconds()*TurnSpeed);
        Boss->SetActorRotation(R);
    }
    const FTransform Pose(Boss->GetActorRotation(),Boss->GetActorLocation());

    if (FollowCue>0.)
    {
        const int32 Latest=FMath::Min(CloseLast,FMath::FloorToInt(ClipTime*60.f));
        for (int32 F=LastSweepFrame+1; F<=Latest; ++F)
            HitSweepFrame(F,FMath::Max(CloseFirst,F-1),Pose,Pose,RisingCutDamage,true);
        LastSweepFrame=FMath::Max(LastSweepFrame,Latest);
    }
    else if (!bWaveReleased && ClipTime >= 58.f/60.f)
    {
        bWaveReleased=true;
        const FVector Start=Center + Boss->GetActorForwardVector()*80.f;
        const FVector Aim=Victim->GetActorLocation()+FVector::UpVector*20.;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(BladeWaveOrigin),false,Boss);
        Query.AddIgnoredActor(Victim);
        if (!GetWorld()->LineTraceTestByChannel(Center,Start,ECC_Visibility,Query))
        {
            FActorSpawnParameters Params;
            Params.Owner=Boss; Params.Instigator=Boss;
            Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            auto* Wave=GetWorld()->SpawnActor<AWHReaperCrescentFan>(AWHReaperCrescentFan::StaticClass(),Start,(Aim-Start).Rotation(),Params);
            if (Wave) Wave->Damage=BladeWaveDamage;
        }
    }
    if (bRearSlash && !bRearSnapReleased && ClipTime >= CloseLast/60.f+.17f)
    {
        bRearSnapReleased=true;
        if (auto* Flick=Boss->FindComponentByClass<UWHLichFingerFlick>())
        {
            auto* Character=Cast<ACharacter>(Victim);
            const FVector Tip=ReaperVisual ? ReaperVisual->GetSocketLocation(TEXT("Bip001-L-Hand")) : Boss->GetActorLocation();
            const bool InStrike = Character && FVector::Dist2D(Tip, Character->GetActorLocation()) <= RearFlickRadius + Character->GetSimpleCollisionRadius()
                && FMath::Abs(Tip.Z - Character->GetActorLocation().Z) <= RearFlickRadius + Character->GetSimpleCollisionHalfHeight();
            Flick->ReleasePush(Character,Tip,InStrike);
        }
    }
    if (ClipTime >= (bClose ? CloseSlash : RisingCut)->GetPlayLength())
    {
        if (bClose && !bRearSlash && BeginFalling(*Victim)) return;
        EndSweep(true);
    }
}

bool UWHLichCombatAI::BeginFalling(APawn& Victim)
{
    auto* Boss = CastChecked<AWHMonsterCharacterBase>(GetOwner());
    if (!FallingSlash || !FallingRecovery) return false;
    auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(&Victim);
    if (!ASC || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return false;

    const UCapsuleComponent* Capsule = Boss->GetCapsuleComponent();
    const FCollisionShape Shape = Capsule->GetCollisionShape();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ReaperBlinkCut), false, Boss);
    FCollisionQueryParams Sight = Query;
    Sight.AddIgnoredActor(&Victim);
    FVector Head = Victim.GetActorLocation() + FVector::UpVector * (Victim.GetSimpleCollisionHalfHeight() * .85f);
    FVector Velocity = Victim.GetVelocity();
    Velocity.Z = 0.f;
    const FVector Lead = (Velocity * FMath::Clamp(FallingLeadSeconds, 0.f, FallContact / 60.f)).GetClampedToMaxSize(240.f);
    if ((!CombatArena || CombatArena->ContainsLocation(Victim.GetActorLocation() + Lead))
        && !GetWorld()->LineTraceTestByChannel(Head, Head + Lead, ECC_Visibility, Sight))
        Head += Lead;
    const FVector Edge = SweepMeshLocal.TransformPosition(FallEdge[FallContact-FallFirst][2]);
    const float FirstYaw = FMath::FRandRange(-180.f,180.f);
    for (int32 I=0; I<12; ++I)
    {
        const FRotator Facing(0.f,FirstYaw + 30.f*I,0.f);
        const FVector End = Head - Facing.RotateVector(Edge);
        const FVector Start = End + FVector::UpVector * 175.f;
        if (CombatArena && !CombatArena->ContainsLocation(FVector(End.X,End.Y,Victim.GetActorLocation().Z))) continue;
        if (GetWorld()->OverlapBlockingTestByProfile(Start,FQuat::Identity,Capsule->GetCollisionProfileName(),Shape,Query) ||
            GetWorld()->SweepTestByProfile(Start,End,FQuat::Identity,Capsule->GetCollisionProfileName(),Shape,Query) ||
            GetWorld()->LineTraceTestByChannel(End,Head,ECC_Visibility, Sight)) continue;
        const FVector Departure = Boss->GetActorLocation();
        if (!Boss->TeleportTo(Start,Facing,false,true)) continue;
        ShowBlinkVeil(Departure,false);
        ShowBlinkVeil(Start,true);
        FollowOrigin = FTransform(Facing,Start);
        FollowPose = FTransform(Facing,End);
        FollowCue = 0.;
        CloseGazeTarget = nullptr;
        FallingCue = GetWorld()->GetTimeSeconds();
        LastSweepFrame = FallFirst-1;
        SweepHits.Reset();
        OnRep_FallingCue();
        Boss->ForceNetUpdate();
        return true;
    }
    return false;
}

void UWHLichCombatAI::OnRep_FallingCue()
{
    if (SweepStart < 0. || FallingCue == 0. || !ReaperVisual) return;
    UAnimSequence* Clip = FallingCue > 0. ? FallingSlash.Get() : FallingRecovery.Get();
    if (!Clip) return;
    if (SweepTrail.IsValid()) SweepTrail->DestroyComponent();
    const auto* GS = GetWorld()->GetGameState();
    const float Age = FMath::Clamp((GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) - FMath::Abs(FallingCue),0.,double(Clip->GetPlayLength()));
    ReaperVisual->PlayAnimation(Clip,false);
    ReaperVisual->SetPlayRate(1.f);
    ReaperVisual->SetPosition(Age,false);
    if (FallingCue > 0. && Age < FallLast/60.f && GetNetMode()!=NM_DedicatedServer)
    {
        auto* Trail = NewObject<UWHLichReaperTrail>(GetOwner());
        SweepTrail = Trail;
        Trail->Start(*ReaperVisual,*Clip,Age,FallFirst/60.f,FallLast/60.f);
    }
}

void UWHLichCombatAI::UpdateFalling()
{
    if (IsChangingPhase()) { EndSweep(); return; }
    auto* Boss = CastChecked<AWHMonsterCharacterBase>(GetOwner());
    const double Now = GetWorld()->GetTimeSeconds();
    const float Age = Now - FMath::Abs(FallingCue);
    if (FallingCue < 0.)
    {
        if (Age >= FallingRecovery->GetPlayLength()) EndSweep(true);
        return;
    }
    auto PoseAt = [this](float Time)
    {
        const float Alpha = FMath::SmoothStep(.15f,FallContact/60.f,Time);
        return FTransform(FollowPose.GetRotation(),FMath::Lerp(FollowOrigin.GetLocation(),FollowPose.GetLocation(),Alpha));
    };
    FHitResult Hit;
    Boss->SetActorLocation(PoseAt(Age).GetLocation(),true,&Hit);
    if (Hit.bBlockingHit) { EndSweep(); return; }
    const int32 Latest = FMath::Min(FallLast,FMath::FloorToInt(Age*60.f));
    for (int32 F=LastSweepFrame+1; F<=Latest; ++F)
    {
        const int32 Prev = FMath::Max(FallFirst,F-1);
        HitSweepFrame(F,Prev,PoseAt(F/60.f),PoseAt(Prev/60.f),FallingDamage);
    }
    LastSweepFrame=FMath::Max(LastSweepFrame,Latest);
    if (Age >= FallingSlash->GetPlayLength())
    {
        FallingCue = -Now;
        OnRep_FallingCue();
        Boss->ForceNetUpdate();
    }
}

void UWHLichCombatAI::InitSweepMeshLocal()
{
    const auto* Boss=CastChecked<AWHMonsterCharacterBase>(GetOwner());
    const auto Bounds=ReaperMesh->GetBounds();
    const float Scale=ReaperHeight/FMath::Max(1.,2.*Bounds.BoxExtent.Z);
    const FQuat Orient=Boss->GetMesh()->GetRelativeRotation().Quaternion();
    SweepMeshLocal=FTransform(Orient,Orient.RotateVector(-Bounds.Origin*Scale)+FVector::UpVector*
        (ReaperHeight*.5f-Boss->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()),FVector(Scale));
}

void UWHLichCombatAI::BeginChargedSlash(APawn& Victim)
{
    auto* Boss=CastChecked<AWHMonsterCharacterBase>(GetOwner());
    if (!bReaperForm || IsChangingPhase() || SweepStart>=0. || !ChargeSlash || !ChargeRecovery || !ReaperMesh) return;
    InitSweepMeshLocal();
    FollowOrigin=FTransform(Boss->GetActorRotation(),Boss->GetActorLocation());
    const FVector Aim=Victim.GetActorLocation()+FVector::UpVector*30.f;
    const FVector Edge=SweepMeshLocal.TransformPosition(ChargeReleaseHub);
    const FRotator Facing(0.f,(Aim-FollowOrigin.GetLocation()).Rotation().Yaw-Edge.Rotation().Yaw,0.f);
    ChargeAim = Victim.GetActorLocation();
    bWaveReleased = false;
    FollowPose=FTransform(Facing,FollowOrigin.GetLocation());
    Boss->GetCharacterMovement()->StopMovementImmediately();
    SweepHits.Reset();
    LastSweepFrame=ChargeFirst-1;
    SweepStart=ChargeCue=GetWorld()->GetTimeSeconds();
    UWHMonsterAudioComponent::Emit(GetOwner(), TEXT("ChargedCrescent"), GetOwner()->GetActorLocation());
    OnRep_SweepStart();
    Boss->ForceNetUpdate();
}

void UWHLichCombatAI::OnRep_ChargeCue()
{
    if (SweepStart<0. || ChargeCue==0. || !ReaperVisual) return;
    UAnimSequence* Clip=ChargeCue>0. ? ChargeSlash.Get() : ChargeRecovery.Get();
    if (!Clip) return;
    if (SweepTrail.IsValid()) SweepTrail->DestroyComponent();
    const auto* GS=GetWorld()->GetGameState();
    const float Age=FMath::Clamp((GS?GS->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds())-FMath::Abs(ChargeCue),0.,double(Clip->GetPlayLength()));
    ReaperVisual->PlayAnimation(Clip,false);
    ReaperVisual->SetPlayRate(1.f);
    ReaperVisual->SetPosition(Age,false);
    if (ChargeCue>0. && Age<ChargeRelease/60.f && GetNetMode()!=NM_DedicatedServer)
    {
        auto* Trail=NewObject<UWHLichReaperTrail>(GetOwner());
        SweepTrail=Trail;
        const FVector Contact=ReaperVisual->GetComponentTransform().TransformPosition(ChargeReleaseHub);
        const FVector Aim=(Contact-GetOwner()->GetActorLocation()).GetSafeNormal2D();
        Trail->Start(*ReaperVisual,*Clip,Age,ChargeFirst/60.f,ChargeLast/60.f,ChargeRelease/60.f,GetOwner()->GetActorQuat().UnrotateVector(Aim));
    }
}

void UWHLichCombatAI::UpdateChargedSlash()
{
    if (IsChangingPhase()) { EndSweep(); return; }
    const double Now=GetWorld()->GetTimeSeconds();
    const float Age=Now-FMath::Abs(ChargeCue);
    if (ChargeCue<0.)
    {
        if (Age>=ChargeRecovery->GetPlayLength()) EndSweep(true);
        return;
    }
    const auto PoseAt=[this](float Time)
    {
        const FQuat Facing=FQuat::Slerp(FollowOrigin.GetRotation(),FollowPose.GetRotation(),FMath::SmoothStep(0.f,.48f,Time));
        const float Step=FMath::SmoothStep(.22f,ChargeRelease/60.f,Time);
        return FTransform(Facing,FMath::Lerp(FollowOrigin.GetLocation(),FollowPose.GetLocation(),Step));
    };
    auto* Boss=CastChecked<AWHMonsterCharacterBase>(GetOwner());
    const FTransform Pose=PoseAt(Age);
    FHitResult Hit;
    Boss->SetActorLocationAndRotation(Pose.GetLocation(),Pose.GetRotation(),true,&Hit);
    if (Hit.bBlockingHit && Hit.GetActor()!=Target.Get()) { EndSweep(); return; }
    if (!bWaveReleased && Age >= ChargeRelease/60.f)
    {
        bWaveReleased=true;
        const FVector Hub=Boss->GetActorTransform().TransformPosition(SweepMeshLocal.TransformPosition(ChargeReleaseHub));
        FVector Direction=(ChargeAim-Hub).GetSafeNormal2D();
        FVector Start=AWHReaperGreatCrescent::ReleaseLeadingEdge(Hub,Direction);
        // For point-blank casts the blade itself can reach past the locked aim point.
        // Let its leading edge cross that point during travel.
        constexpr double LeadIn = 90.;
        const FVector CastAxis = (ChargeAim - FollowOrigin.GetLocation()).GetSafeNormal2D();
        if (!CastAxis.IsNearlyZero() && (FVector::DotProduct(Direction, CastAxis) <= 0.
            || FVector::DotProduct(ChargeAim-Start, Direction) < LeadIn))
        {
            Direction = CastAxis;
            Start = FVector(ChargeAim.X, ChargeAim.Y, Hub.Z) - Direction * LeadIn;
        }
        Start.Z = FMath::Clamp(Start.Z, ChargeAim.Z - 30., ChargeAim.Z + 30.);
        float Reach=ChargeRange;
        if (CombatArena && CombatArena->Bounds)
        {
            const auto* Bounds=CombatArena->Bounds.Get();
            const FVector Extent=Bounds->GetScaledBoxExtent();
            const FQuat Rotation=Bounds->GetComponentQuat();
            const FVector Local=Rotation.UnrotateVector(Start-Bounds->GetComponentLocation());
            const FVector Ray=Rotation.UnrotateVector(Direction);
            Reach=2.f*Extent.Size2D();
            for (int32 Axis=0; Axis<2; ++Axis)
                if (!FMath::IsNearlyZero(Ray[Axis]))
                    Reach=FMath::Min(Reach,float((FMath::Sign(Ray[Axis])*Extent[Axis]-Local[Axis])/Ray[Axis]));
        }
        if (!Direction.IsNearlyZero() && Reach>0.f)
        {
            const FTransform Transform(Direction.Rotation(),Start);
            if (auto* Wave=GetWorld()->SpawnActorDeferred<AWHReaperGreatCrescent>(AWHReaperGreatCrescent::StaticClass(),Transform,Boss,Boss,ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
            {
                Wave->TargetHeight=ChargeAim.Z;
                Wave->Damage=ChargeDamage;
                Wave->TravelDistance=Reach;
                Wave->FinishSpawning(Transform);
            }
        }
    }
    if (Age>=ChargeSlash->GetPlayLength())
    {
        ChargeCue=-Now;
        OnRep_ChargeCue();
        Boss->ForceNetUpdate();
    }
}

bool UWHLichCombatAI::FindRearSpot(const APawn& Victim,FVector& Spot) const
{
    const auto* Boss=CastChecked<ACharacter>(GetOwner());
    const auto* Capsule=Boss->GetCapsuleComponent();
    const FVector Center=Victim.GetActorLocation();
    const FVector Back=-Victim.GetActorForwardVector().GetSafeNormal2D();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ReaperRearBlink),false,Boss);
    if (CombatArena) Query.AddIgnoredActor(CombatArena);
    FCollisionQueryParams Sight=Query;
    Sight.AddIgnoredActor(&Victim);
    for (float Yaw : {0.f,30.f,-30.f,55.f,-55.f})
    {
        Spot=Center+Back.RotateAngleAxis(Yaw,FVector::UpVector)*190.f;
        if (CombatArena && CombatArena->Bounds)
        {
            const auto* Box=CombatArena->Bounds.Get();
            const FVector Local=Box->GetComponentQuat().UnrotateVector(Spot-Box->GetComponentLocation());
            const FVector Extent=Box->GetScaledBoxExtent();
            if (FMath::Abs(Local.X)+Capsule->GetScaledCapsuleRadius()>Extent.X ||
                FMath::Abs(Local.Y)+Capsule->GetScaledCapsuleRadius()>Extent.Y) continue;
        }
        FHitResult Floor;
        if (!GetWorld()->LineTraceSingleByChannel(Floor,Spot+FVector::UpVector*70.f,Spot-FVector::UpVector*300.f,ECC_Visibility,Query)
            || !Boss->GetCharacterMovement()->IsWalkable(Floor) || Cast<APawn>(Floor.GetActor())) continue;
        Spot.Z=Floor.ImpactPoint.Z+Capsule->GetScaledCapsuleHalfHeight()+12.f;
        if (!GetWorld()->OverlapBlockingTestByChannel(Spot,FQuat::Identity,Capsule->GetCollisionObjectType(),
                Capsule->GetCollisionShape(),Query,FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()))
            && !GetWorld()->LineTraceTestByChannel(Center,Spot,ECC_Visibility,Sight)) return true;
    }
    return false;
}

void UWHLichCombatAI::BeginRearSlash(APawn& Victim)
{
    auto* Boss=CastChecked<AWHMonsterCharacterBase>(GetOwner());
    FVector Spot;
    if (!FindRearSpot(Victim,Spot)) return;
    InitSweepMeshLocal();
    const FVector Departure=Boss->GetActorLocation();
    const FVector MeshForward=SweepMeshLocal.GetRotation().RotateVector(FVector(-.09584575,.99539620,0));
    const FRotator Facing(0,(Victim.GetActorLocation()-Spot).Rotation().Yaw-MeshForward.Rotation().Yaw,0);
    if (!Boss->TeleportTo(Spot,Facing,false,true)) return;
    Boss->GetCharacterMovement()->StopMovementImmediately();
    ShowBlinkVeil(Departure,false);
    ShowBlinkVeil(Spot,true);
    bRearSlash=true;
    UWHMonsterAudioComponent::Emit(GetOwner(), TEXT("RearBlinkSlash"), GetOwner()->GetActorLocation());
    bRearSnapReleased=false;
    PlanCloseSlash(Victim);
    LastSweepFrame=CloseFirst-1;
    SweepHits.Reset();
    SweepStart=FollowCue=GetWorld()->GetTimeSeconds();
    NextRearBlink=SweepStart+RearBlinkCooldown;
    OnRep_FollowCue();
    Boss->ForceNetUpdate();
}
