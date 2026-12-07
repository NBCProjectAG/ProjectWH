#include "WHLichRainFinale.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"
#include "WHLichOrb.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "WH/Combat/WHCombatStatics.h"

namespace
{
constexpr float StrikeRadius = 25.f;
constexpr float LightningWarningLeadSeconds = .52f;
constexpr float LockLead = .50f;
constexpr float FinaleLead = 1.f;
constexpr float StrikeSpread = .37f;
constexpr float ArcLife = .10f;
constexpr int32 SkyBeamCount = 16;
static_assert(SkyBeamCount <= 16, "VisibleSkyContacts has one bit per sky beam.");
constexpr float SkyBeamRadius = 180.f;
constexpr float SkyBeamHeight = 2400.f;
constexpr float SkyBeamFall = .09f;
constexpr float SkyBeamAfterglow = .27f;

// A permutation of 48 temporal slots mixes all three distance bands.
float StrikeDelay(int32 Seed,int32 Volley,int32 Index)
{
    const uint32 Key=uint32(Seed)+uint32(Volley)*127u;
    const uint32 Slot=(Index*19u+Key)%48u;
    const uint32 Hash=HashCombineFast(Key,GetTypeHash(Index));
    return (Slot + (Hash%1000u)*.001f)*(StrikeSpread/48.f);
}

void EnsureSlots(UInstancedStaticMeshComponent& Mesh,int32 Count)
{
    if (Mesh.GetInstanceCount()==Count) return;
    Mesh.ClearInstances();
    TArray<FTransform> Hidden;
    Hidden.Init(FTransform(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector),Count);
    Mesh.AddInstances(Hidden,false,false,false);
}
constexpr int32 BandCounts[] = {20,16,11};

}

bool AWHLichRainFinale::InDuelStormLane(FVector Site,float Footprint) const
{
    if (!bLastStand || !IsValid(DuelPoseTarget) || !GetOwner()) return false;
    const FVector2D Start(DuelPoseTarget->GetActorLocation());
    // Protect the outgoing line beyond the lich as well, through the wall impact.
    const FVector2D Direction=(FVector2D(FireOrigin)-Start).GetSafeNormal();
    const FVector2D Delta=FVector2D(Site)-Start;
    const double Along=FMath::Max(0.,FVector2D::DotProduct(Delta,Direction));
    return (Delta-Direction*Along).SizeSquared() < FMath::Square(360.f+Footprint);
}

float AWHLichRainFinale::StormImpactRadius(int32 Site) const
{
    return bLastStand && SkySiteIndices.Contains(Site) ? SkyBeamRadius : StrikeRadius;
}

FVector AWHLichRainFinale::StrikeLocation(int32 Index) const
{
    if (Index==StormSites.Num()) return StormTracked;
    return StormSites[Index];
}

void AWHLichRainFinale::PickStormSites()
{
    StormSites.Reset();
    SkySiteIndices.Reset();
    constexpr int32 LasersPerBand[]={2,8,6};
    static_assert(LasersPerBand[0]+LasersPerBand[1]+LasersPerBand[2]==SkyBeamCount);
    StormSites.Reserve(47);
    const FTransform Arena=GetActorTransform();
    const FVector Local=Arena.InverseTransformPosition(GetOwner()->GetActorLocation());
    const FVector2D Bounds=Extent*.98;
    const FVector2D Center(FMath::Clamp(Local.X,-Bounds.X,Bounds.X),FMath::Clamp(Local.Y,-Bounds.Y,Bounds.Y));
    const FVector2D Corner(Center.X>0?-Bounds.X:Bounds.X,Center.Y>0?-Bounds.Y:Bounds.Y);
    const double Reach=(Corner-Center).Size();
    const double Near=FMath::Min(650.,Reach/3.);
    const double Mid=FMath::Min(1500.,2.*Reach/3.);
    const double Edges[]={0.,Near,Mid,Reach};
    FRandomStream R(StormSeed + StormVolley*113);
    const FVector2D TargetLocal(Arena.InverseTransformPosition(StormTarget->GetActorLocation()));
    FVector2D Exit=(TargetLocal-Center).GetSafeNormal();
    if (Exit.IsNearlyZero()) Exit=(Corner-Center).GetSafeNormal();
    // Keep a capsule-wide radial passage past the near/middle boundary.
    const FVector2D ExitEnd=Center+Exit*(Near+StrikeRadius*2.);
    const FVector2D Route=ExitEnd-Center;
    const auto InPassage=[&](const FVector2D& Point,float Radius)
    {
        const double Along=FMath::Clamp(FVector2D::DotProduct(Point-Center,Route)/FMath::Max(1.,Route.SizeSquared()),0.,1.);
        return (Point-Center-Along*Route).SizeSquared()<FMath::Square(Radius+95.);
    };
    for (int32 Band=0;Band<3;++Band)
    {
        for (int32 I=0;I<(bLastStand ? (Band == 0 ? 4 : Band == 1 ? 16 : 27) : BandCounts[Band]);++I)
        {
            const bool Laser=bLastStand && I<LasersPerBand[Band];
            const float Footprint=Laser ? SkyBeamRadius : StrikeRadius;
            const double Inner=Edges[Band],Outer=Edges[Band+1];
            // The far corner also supplies a valid ray in narrow or off-centre arenas.
            FVector2D Site=Center+(Corner-Center).GetSafeNormal()*R.FRandRange(Inner,Outer);
            double BestSeparation=-1.;
            for (int32 Try=0;Try<128;++Try)
            {
                const double Angle=R.FRandRange(0.f,2.f*PI);
                const FVector2D Dir(FMath::Cos(Angle),FMath::Sin(Angle));
                double Limit=Outer;
                if (FMath::Abs(Dir.X)>UE_SMALL_NUMBER)
                    Limit=FMath::Min(Limit,((Dir.X>0?Bounds.X:-Bounds.X)-Center.X)/Dir.X);
                if (FMath::Abs(Dir.Y)>UE_SMALL_NUMBER)
                    Limit=FMath::Min(Limit,((Dir.Y>0?Bounds.Y:-Bounds.Y)-Center.Y)/Dir.Y);
                if (Limit<=Inner) continue;
                const double Radius=FMath::Sqrt(FMath::Lerp(Inner*Inner,Limit*Limit,double(R.FRand())));
                const FVector2D Candidate=Center+Dir*Radius;
                if (InPassage(Candidate,Footprint)) continue;
                const FVector World=Arena.TransformPosition(FVector(Candidate,0));
                if (InDuelStormLane(World,Footprint)) continue;
                double Separation=TNumericLimits<double>::Max();
                for (const FVector& Other : StormSites)
                    Separation=FMath::Min(Separation,FVector::DistSquared2D(Other,World));
                if (Separation>BestSeparation) {Site=Candidate;BestSeparation=Separation;}
                if (Separation>=FMath::Square(2.*Footprint)) break;
            }
            if (BestSeparation<0. && (InPassage(Site,Footprint) || InDuelStormLane(Arena.TransformPosition(FVector(Site,0)),Footprint))) continue;
            if (Laser) SkySiteIndices.Add(StormSites.Num());
            StormSites.Add(Arena.TransformPosition(FVector(Site,0)));
        }
    }
}

void AWHLichRainFinale::UpdateStorm(float Age,const TArray<ACharacter*>& Players)
{
    const float Last = Beat == ELichRainBeat::WaitingForTarget ? Age+1.f : (bLastStand ? StormEndTime() : RainSeconds-FinaleLead);
    if (StormStrikeTime<0.f || (bStrikeSpent && Age>=StormStrikeTime+StrikeSpread+(bLastStand ? SkyBeamAfterglow : ArcLife) && StormStrikeTime+1.f<=Last+.001f))
    {
        StormStrikeTime=StormStrikeTime<0.f ? FMath::Min(2.f,Last) : StormStrikeTime+1.f;
        ++StormVolley;
        StormTarget=Players[(StormVolley-1)%Players.Num()];
        PickStormSites();
        bStrikeSpent=false;
        ResolvedStormSites=0;
        StormVictims.Reset();
        StormTracked = StormTarget->GetActorLocation();
        StormTracked.Z = StormTarget->GetActorLocation().Z-StormTarget->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        ForceNetUpdate();
    }
    if (!bStrikeSpent && Age<StormStrikeTime+StrikeDelay(StormSeed,StormVolley,StormSites.Num())-LockLead && IsValid(StormTarget))
        StormTracked = StormTarget->GetActorLocation()-FVector::UpVector*StormTarget->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    if (bStrikeSpent || Age<StormStrikeTime) return;
    const int32 Count=StormSites.Num()+1;
    uint64 Due=0;
    for(int32 I=0;I<Count;++I)
    {
        const uint64 Bit=uint64(1)<<I;
        if (!(ResolvedStormSites&Bit) && Age>=StormStrikeTime+StrikeDelay(StormSeed,StormVolley,I)) Due|=Bit;
    }
    if (!Due) return;
    ResolvedStormSites|=Due;
    bStrikeSpent=ResolvedStormSites==((uint64(1)<<Count)-1);
    for (ACharacter* Player : Players)
    {
        if (StormVictims.Contains(Player)) continue;
        const auto Inside = [&](int32 Site)
        {
            const FVector Center=StrikeLocation(Site);
            const auto* Capsule=Player->GetCapsuleComponent();
            return !InDuelStormLane(Center,StormImpactRadius(Site)) && FVector::Dist2D(Player->GetActorLocation(),Center)<=StormImpactRadius(Site)
                && FMath::Abs(Player->GetActorLocation().Z-Center.Z)<Capsule->GetScaledCapsuleHalfHeight()+220.f;
        };
        bool bHit=false;
        for(int32 I=0;I<Count && !bHit;++I) bHit=(Due&(uint64(1)<<I)) && Inside(I);
        if (!bHit) continue;
        auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Player);
        if (!ASC || FWHCombatStatics::IsInvulnerable(ASC) || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging")))) continue;
        StormVictims.Add(Player);
        FWHCombatStatics::ApplyRowDamage(GetOwner(),GetOwner(),ASC,Spell->StormDamageId);
    }
}

float AWHLichRainFinale::MarshRadius(float Age) const
{
    const FVector Local=GetActorTransform().InverseTransformPosition(GetOwner()->GetActorLocation());
    const float Far=FVector2D(Extent.X+FMath::Abs(Local.X),Extent.Y+FMath::Abs(Local.Y)).Size()*1.15f+60.f;
    const float Pull=bLastStand ? 0.f : FMath::SmoothStep(RainSeconds-FMath::Min(2.3f,RainSeconds*.32f),RainSeconds,Age);
    return Far*FMath::Square(1.f-Pull);
}

bool AWHLichRainFinale::IsOnMarsh(const FVector& Feet) const
{
    const auto* GS=GetWorld()->GetGameState();
    if (!GS || !GetOwner() || StartTime<0) return false;
    const float Age=GS->GetServerWorldTimeSeconds()-StartTime;
    if (Age<.12f || !StormActive(Age)) return false;
    const FVector Local=GetActorTransform().InverseTransformPosition(Feet);
    if (FMath::Abs(Local.X)>Extent.X || FMath::Abs(Local.Y)>Extent.Y) return false;
    const FVector Delta=Feet-GetOwner()->GetActorLocation();
    const float Radius=MarshRadius(Age);
    // Midpoint of the rippling opacity edge in M_LichMarshWater.
    const double Ripple=FMath::Sin(Delta.X*.017+Age*.8)+.7*FMath::Sin(Delta.Y*.023-Delta.X*.006-Age*.65);
    return Delta.Size2D()+Ripple*FMath::Min(32.f,Radius*.12f)<=Radius*.96f;
}

float AWHLichRainFinale::GetMarshSurfaceZ() const
{
    return StormInk->GetComponentLocation().Z + 7.f;
}

float AWHLichMarshHands::WadingSurfaceZ() const
{
    const auto* Finale = Cast<AWHLichRainFinale>(GetAttachParentActor());
    return Finale ? Finale->GetMarshSurfaceZ() : Super::WadingSurfaceZ();
}

bool AWHLichRainFinale::HasVisibleRain() const
{
    return Drops->IsVisible() && Drops->GetInstanceCount() > 0 && !IsActorBeingDestroyed();
}

bool AWHLichMarshHands::AreDropsFalling(float RainAge) const
{
    const auto* Finale = Cast<AWHLichRainFinale>(GetAttachParentActor());
    return Finale && Finale->HasVisibleRain();
}

bool AWHLichMarshHands::IsTargetInRange(ACharacter* Target) const
{
    const auto* Marsh=Cast<AWHLichRainFinale>(GetAttachParentActor());
    if (!Marsh || !IsValid(Target) || !Target->IsPlayerControlled()) return false;
    const auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
    const FVector Feet=Target->GetActorLocation()-FVector::UpVector*Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    return ASC && !ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))
        && FMath::Abs(Feet.Z-GetActorLocation().Z)<=GroundHeightTolerance() && Marsh->IsOnMarsh(Feet);
}

void AWHLichRainFinale::RenderThunder(float Since, int32 Count)
{
    if (Since < 0.f || Count < 1 || Count > 64 || ThunderSounds.Num() != 5) return;
    if (bLastStand)
    {
        if (ThunderVolley != StormVolley)
        {
            ThunderVolley = StormVolley;
            HeardLastStandStrikes = 0;
        }
        for (int32 Site = 0; Site < Count; ++Site)
        {
            const uint64 Bit = uint64(1) << Site;
            const float Elapsed = Since - StrikeDelay(StormSeed, StormVolley, Site);
            if ((HeardLastStandStrikes & Bit) || Elapsed < 0.f) continue;
            HeardLastStandStrikes |= Bit;
            const FVector Location = StrikeLocation(Site);
            if (Elapsed >= .35f || InDuelStormLane(Location, StormImpactRadius(Site))) continue;
            FRandomStream Variant(HashCombineFast(StormSeed, HashCombineFast(StormVolley, Site)));
            auto* Sound = LastStandThunderRolls[Variant.RandRange(0, LastStandThunderRolls.Num()-1)].Get();
            // Let one of the actual strikes ring out across the room, clear of the spatial voice limit.
            if (!DistantRumble.IsValid() || !DistantRumble->IsPlaying())
            {
                DistantRumble = UGameplayStatics::SpawnSound2D(this, Sound, ThunderGain);
                continue;
            }
            if (auto* Voice = UGameplayStatics::SpawnSoundAttached(Sound, GetRootComponent(), NAME_None,
                Location, EAttachLocation::KeepWorldPosition, true, ThunderGain, 1.f, 0.f, BarrageAttenuation, StrikeConcurrency))
                ThunderVoices.Add(Voice);
        }
        return;
    }
    if (ThunderVolley != StormVolley)
    {
        const APawn* Listener = UGameplayStatics::GetPlayerPawn(this, 0);
        if (!Listener) return;
        ThunderVolley = StormVolley;
        PendingNearThunder = 0;
        DistantStrike = INDEX_NONE;
        int32 Nearest = INDEX_NONE, Second = INDEX_NONE;
        double FirstDist = FMath::Square(850.), SecondDist = FirstDist;
        for (int32 I = 0; I < Count; ++I)
        {
            if (InDuelStormLane(StrikeLocation(I),StormImpactRadius(I))) continue;
            const double D = FVector::DistSquared2D(Listener->GetActorLocation(), StrikeLocation(I));
            if (D < FirstDist)
            {
                Second = Nearest; SecondDist = FirstDist;
                Nearest = I; FirstDist = D;
            }
            else if (D < SecondDist) { Second = I; SecondDist = D; }
        }
        ClosestThunderStrike = Nearest;
        if (Nearest != INDEX_NONE) PendingNearThunder |= uint64(1) << Nearest;
        if (Second != INDEX_NONE && SecondDist < FMath::Square(450.) &&
            FMath::Abs(StrikeDelay(StormSeed,StormVolley,Nearest) - StrikeDelay(StormSeed,StormVolley,Second)) > .13f)
            PendingNearThunder |= uint64(1) << Second;
        // One diffuse roll represents the whole remaining field.
        for (int32 I = 0; I < Count; ++I)
            if (!(PendingNearThunder & (uint64(1) << I)) && !InDuelStormLane(StrikeLocation(I),StormImpactRadius(I))) { DistantStrike = I; break; }
    }
    for (int32 I = 0; I < Count; ++I)
    {
        const uint64 Bit = uint64(1) << I;
        if (!(PendingNearThunder & Bit) && I != DistantStrike) continue;
        if (InDuelStormLane(StrikeLocation(I),StormImpactRadius(I))) continue;
        const float Elapsed = Since - StrikeDelay(StormSeed,StormVolley,I);
        if (Elapsed < 0.f) continue;
        FRandomStream Random(HashCombineFast(GetTypeHash(StormSeed), HashCombineFast(GetTypeHash(StormVolley), GetTypeHash(I))));
        if (I == DistantStrike)
        {
            DistantStrike = INDEX_NONE;
            if (Elapsed > .35f || (DistantRumble.IsValid() && DistantRumble->IsPlaying())) continue;
            auto* Roll = UGameplayStatics::SpawnSoundAttached(ThunderSounds[Random.RandRange(2,4)], GetRootComponent(),
                NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, true, ThunderGain*.36f);
            DistantRumble = Roll;
            if (Roll) { Roll->SetLowPassFilterEnabled(true); Roll->SetLowPassFilterFrequency(760.f); }
        }
        else
        {
            PendingNearThunder &= ~Bit;
            if (Elapsed > .35f) continue;
            const int32 Variant = Random.RandRange(0,1);
            USoundWave* Impact = ThunderSounds[Variant];
            if (I == ClosestThunderStrike && SkyThunderSounds.IsValidIndex(Variant) && SkyThunderSounds[Variant])
                Impact = SkyThunderSounds[Variant];
            if (auto* Voice = UGameplayStatics::SpawnSoundAttached(Impact, GetRootComponent(),
                NAME_None, StrikeLocation(I), EAttachLocation::KeepWorldPosition, true, ThunderGain,
                1.f, 0.f, ThunderAttenuation, ThunderConcurrency))
                ThunderVoices.Add(Voice);
        }
    }
}

namespace
{
constexpr int32 ArcLinks=10;
constexpr int32 ArcBranches=2;
}

bool AWHLichRainFinale::RenderSkyContact(int32 Slot,const FVector& Ground,float T)
{
    const uint16 Bit=uint16(1u<<Slot);
    const bool Visible=T>=0.f && T<SkyBeamAfterglow;
    if (!Visible && !(VisibleSkyContacts&Bit)) return false;
    if (Visible) VisibleSkyContacts|=Bit;
    else VisibleSkyContacts&=~Bit;
    const FTransform Hidden(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector);
    FTransform Ring=Hidden;
    float Opacity=0.f;
    if (T>=0.f && T<SkyBeamAfterglow)
    {
        const float Age=T/SkyBeamAfterglow;
        const float Radius=FMath::Lerp(SkyBeamRadius*.8f,380.f,1.f-FMath::Square(1.f-Age));
        FVector Surface=Ground;
        Surface.Z=FMath::Max(Ground.Z,GetMarshSurfaceZ())+3.f;
        Ring=FTransform(FQuat::Identity,Surface,FVector(Radius*.02f,Radius*.02f,1.f));
        Opacity=1.f-FMath::SmoothStep(.40f,1.f,Age);
    }
    SkyRipples->SetCustomDataValue(Slot,0,Opacity,false);
    SkyRipples->UpdateInstanceTransform(Slot,Ring,true,false,true);

    // Reveal only the moving section of each fixed zigzag, keeping adjacent links joined.
    for (int32 Branch=0; Branch<ArcBranches; ++Branch)
    {
        // A strike keeps its shape across frames and across clients.
        FRandomStream Shape(HashCombineFast(GetTypeHash(StormSeed),GetTypeHash(StormVolley*64+Slot*2+Branch)));
        float Angle=Shape.FRandRange(-PI,PI);
        const float Twist=Shape.FRandRange(-2.1f,2.1f);
        const float Delay=Branch==0 ? 0.f : Shape.FRandRange(.012f,.048f);
        const float Travel=Shape.FRandRange(.145f,.195f);
        const float Head=FMath::Max(0.f,(T-Delay)/Travel);
        const float Tail=FMath::Max(0.f,Head-Shape.FRandRange(.26f,.53f));
        const float Height=SkyBeamHeight*(Branch==0 ? 1.f : Shape.FRandRange(.62f,.95f));
        const float Width=Shape.FRandRange(.14f,.25f);
        FVector Points[ArcLinks+1];
        for (int32 J=0; J<=ArcLinks; ++J)
        {
            Angle+=Twist/ArcLinks+Shape.FRandRange(-.92f,.92f);
            const float Rad=SkyBeamRadius*Shape.FRandRange(1.06f,1.39f);
            const float Jitter=J==0 || J==ArcLinks ? 0.f : Shape.FRandRange(-.34f,.34f);
            Points[J]=Ground+FVector(Rad*FMath::Cos(Angle),Rad*FMath::Sin(Angle),Height*(J+Jitter)/ArcLinks);
        }
        for (int32 K=0; K<ArcLinks; ++K)
        {
            const int32 Index=(Slot*ArcBranches+Branch)*ArcLinks+K;
            FTransform Link=Hidden;
            const float A=FMath::Max(0.f,Tail*ArcLinks-K);
            const float B=FMath::Min(1.f,Head*ArcLinks-K);
            if (B>A && T>=0.f && T<SkyBeamAfterglow)
            {
                const FVector Start=Points[K], Segment=Points[K+1]-Start;
                const FVector Axis=Segment*(B-A);
                Link=FTransform(FRotationMatrix::MakeFromZ(Axis).ToQuat(),Start+Segment*((A+B)*.5f),
                    FVector(Width,Width,Axis.Size()*.0102f));
                SkyElectricity->SetCustomDataValue(Index,0,Ground.Z,false);
            }
            SkyElectricity->UpdateInstanceTransform(Index,Link,true,false,true);
        }
    }
    return true;
}

void AWHLichRainFinale::RenderSkyBarrage(float Age)
{
    const bool Active = StormActive(Age) && StormStrikeTime>=0.f;
    const float Cover = FMath::SmoothStep(0.f,1.25f,Age) *
        (Beat == ELichRainBeat::WaitingForTarget ? 1.f : 1.f-FMath::SmoothStep(StormEndTime()-.65f,StormEndTime()+.4f,Age));
    StormCeiling->SetVisibility(Cover > 0.f);
    if (Cover > 0.f && Extent.GetMin() > 0.f)
    {
        if (!StormCeilingMID)
        {
            StormCeiling->SetRelativeLocation(FVector(0,0,SkyBeamHeight+18.f));
            const float HalfSize = Extent.Size()+SkyBeamHeight*9.f;
            StormCeiling->SetRelativeScale3D(FVector(HalfSize*.02f,HalfSize*.02f,1.f));
            StormCeilingMID=StormCeiling->CreateDynamicMaterialInstance(0);
        }
        if (StormCeilingMID) StormCeilingMID->SetScalarParameterValue(TEXT("Cover"),Cover);
    }
    const bool ShowFlashes=Active && (bLastStand || (Beat==ELichRainBeat::Rain && Age<RainSeconds-2.3f));
    CloudFlashes->SetVisibility(ShowFlashes);
    if (ShowFlashes) EnsureSlots(*CloudFlashes,SkyBeamCount);
    SkySeals->SetVisibility(Active);
    SkyBeams->SetVisibility(Active);
    SkyRipples->SetVisibility(Active);
    SkyElectricity->SetVisibility(Active);
    if (!Active) return;
    if (SkySoundVolley != StormVolley)
    {
        SkySoundVolley = StormVolley;
        HeardSkyFalls = HeardSkyHits = 0;
        ForegroundSkySlot = INDEX_NONE;
    }
    if (ForegroundSkySlot == INDEX_NONE)
    {
        if (const APawn* Listener = UGameplayStatics::GetPlayerPawn(this, 0))
        {
            double BestDistance = TNumericLimits<double>::Max();
            for (int32 Slot = 0; Slot < SkySiteIndices.Num(); ++Slot)
            {
                const int32 Site = SkySiteIndices[Slot];
                if (!StormSites.IsValidIndex(Site) || InDuelStormLane(StormSites[Site], SkyBeamRadius)) continue;
                const double Distance = FVector::DistSquared2D(Listener->GetActorLocation(), StormSites[Site]);
                if (Distance < BestDistance)
                {
                    BestDistance = Distance;
                    ForegroundSkySlot = Slot;
                }
            }
        }
    }
    bool ContactsChanged=false;
    EnsureSlots(*SkyBeams,SkyBeamCount);
    EnsureSlots(*SkySeals,SkyBeamCount);
    EnsureSlots(*SkyRipples,SkyBeamCount);
    EnsureSlots(*SkyElectricity,SkyBeamCount*ArcBranches*ArcLinks);
    for (int32 I=0; I<SkyBeamCount; ++I)
    {
        const int32 Site=SkySiteIndices.IsValidIndex(I) ? SkySiteIndices[I] : INDEX_NONE;
        const bool Last=I==SkyBeamCount-1;
        FTransform ColumnPose(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector);
        FTransform Seal=ColumnPose;
        FTransform Flash=ColumnPose;
        const bool Allowed=StormSites.IsValidIndex(Site) && !InDuelStormLane(StormSites[Site],SkyBeamRadius);
        ContactsChanged |= RenderSkyContact(I,Allowed ? FVector(StormSites[Site]) : FVector::ZeroVector,
            Allowed ? Age-StormStrikeTime-StrikeDelay(StormSeed,StormVolley,Site) : -1.f);
        if (Allowed)
        {
            const FVector Ground=StormSites[Site];
            const FVector Top=Ground+FVector::UpVector*SkyBeamHeight;
            const float T=Age-StormStrikeTime-StrikeDelay(StormSeed,StormVolley,Site);
            const uint16 Bit = uint16(1) << I;
            if (T >= -.22f && T < 0.f && !(HeardSkyFalls & Bit))
            {
                HeardSkyFalls |= Bit;
                if (I == ForegroundSkySlot)
                    UGameplayStatics::PlaySound2D(this, SkyFallSound, ThunderGain * 1.3f);
                else UGameplayStatics::SpawnSoundAttached(SkyFallSound, GetRootComponent(), NAME_None,
                    Ground + FVector::UpVector*330.f, EAttachLocation::KeepWorldPosition, true,
                    ThunderGain*.38f, 1.1f, 0.f, BarrageAttenuation, SkyFallConcurrency);
            }
            if (T >= 0.f && T < SkyBeamAfterglow && !(HeardSkyHits & Bit))
            {
                HeardSkyHits |= Bit;
                if (I == ForegroundSkySlot)
                    UGameplayStatics::PlaySound2D(this, SkyHitSound, ThunderGain * 1.25f);
                else UGameplayStatics::SpawnSoundAttached(SkyHitSound, GetRootComponent(), NAME_None,
                    Ground, EAttachLocation::KeepWorldPosition, true, ThunderGain*.46f,
                    .95f, 0.f, BarrageAttenuation, SkyHitConcurrency);
            }
            if (ShowFlashes && T>-.36f && T<-SkyBeamFall)
            {
                const float Pulse=FMath::SmoothStep(-.36f,-.19f,T)*(1.f-FMath::SmoothStep(-.16f,-SkyBeamFall,T));
                Flash=FTransform(FQuat::Identity,Top,FVector(12.f*Pulse,10.f*Pulse,1.f));
            }
            if (T>=-LightningWarningLeadSeconds && T<SkyBeamAfterglow)
            {
                const float Open=FMath::SmoothStep(-LightningWarningLeadSeconds,-SkyBeamFall,T);
                Seal=FTransform(FRotator(0,0,180),Top,FVector(Open*SkyBeamRadius*.027f));
            }
            if (T>=-SkyBeamFall && T<SkyBeamAfterglow)
            {
                const float Fall=FMath::Clamp((T+SkyBeamFall)/SkyBeamFall,0.f,1.f);
                const float Length=SkyBeamHeight*Fall*Fall;
                const float Fade=1.f-FMath::SmoothStep(.10f,SkyBeamAfterglow,T);
                const float Width=SkyBeamRadius*.02f*Fade;
                ColumnPose=FTransform(FQuat::Identity,Top-FVector::UpVector*(Length*.5f),
                    FVector(Width,Width,Length*.01f));
            }
        }
        if (ShowFlashes) CloudFlashes->UpdateInstanceTransform(I,Flash,true,Last,true);
        SkySeals->UpdateInstanceTransform(I,Seal,true,Last,true);
        SkyBeams->UpdateInstanceTransform(I,ColumnPose,true,Last,true);
    }
    if (ContactsChanged)
    {
        SkyRipples->MarkRenderStateDirty();
        SkyElectricity->MarkRenderStateDirty();
    }
}

void AWHLichRainFinale::RenderStorm(float Age)
{
    const bool Active = StormActive(Age) && GetOwner() && Extent.GetMin()>0;
    StormInk->SetVisibility(Active);
    if (bLastStand) RenderSkyBarrage(Age);
    bool ShowWarnings=false,ShowBolts=false;
    if (Active)
    {
        if (!MarshMID)
        {
            MarshMID=StormInk->CreateDynamicMaterialInstance(0);
            StormInk->AddInstance(FTransform(FQuat::Identity,FVector(0,0,7),FVector(Extent.X*.02,Extent.Y*.02,1)));
        }
        const FVector Center=GetOwner()->GetActorLocation();
        const float Pull=bLastStand ? 0.f : FMath::SmoothStep(RainSeconds-FMath::Min(2.3f,RainSeconds*.32f),RainSeconds,Age);
        const float Fill=FMath::SmoothStep(0.f,1.0f,Age);
        StormInk->SetRelativeLocation(FVector::UpVector*(Fill*5.f*(1.f-Pull)));
        if (MarshMID)
        {
            MarshMID->SetVectorParameterValue(TEXT("CasterXY"),FLinearColor(Center.X,Center.Y,0,1));
            MarshMID->SetScalarParameterValue(TEXT("RadiusCm"),MarshRadius(Age));
            MarshMID->SetScalarParameterValue(TEXT("StormAge"),Age);
            MarshMID->SetScalarParameterValue(TEXT("Fill"),Fill);
        }
        if (StormVolley>0)
        {
            const float Since=Age-StormStrikeTime;
            const int32 Count=StormSites.Num()+1;
            RenderThunder(Since, Count);
            constexpr int32 Segments=9;
            EnsureSlots(*StormWarnings,Count);
            EnsureSlots(*StormArcs,Count*Segments);
            const bool NewVolley=VisualVolley!=StormVolley;
            VisualVolley=StormVolley;
            const FTransform Hidden(FQuat::Identity,FVector::ZeroVector,FVector::ZeroVector);
            uint64 WarningsNow=0, ArcsNow=0;
            bool DirtyWarnings=false, DirtyArcs=false;
            for(int32 K=0;K<Count;++K)
            {
                const float Elapsed=Since-StrikeDelay(StormSeed,StormVolley,K);
                const uint64 Bit=uint64(1)<<K;
                const bool SafeLane=InDuelStormLane(StrikeLocation(K),StormImpactRadius(K));
                if (!SafeLane && Elapsed>=-LightningWarningLeadSeconds && Elapsed<0)
                {
                    WarningsNow|=Bit;
                    if (NewVolley || !(VisibleWarnings&Bit) || K==Count-1)
                    {
                        FVector WarningPosition = StrikeLocation(K);
                        WarningPosition.Z = FMath::Max(WarningPosition.Z + 4., GetMarshSurfaceZ() + 1.);
                        const float Radius=StormImpactRadius(K);
                        const FTransform Mark(FQuat::Identity,WarningPosition,FVector(Radius*.02f,Radius*.02f,1));
                        StormWarnings->UpdateInstanceTransform(K,Mark,true,false,true);
                        DirtyWarnings=true;
                    }
                }
                else if (VisibleWarnings&Bit)
                {
                    StormWarnings->UpdateInstanceTransform(K,Hidden,false,false,true);
                    DirtyWarnings=true;
                }
                if (SafeLane || Elapsed<0 || Elapsed>=ArcLife)
                {
                    if (VisibleArcs&Bit)
                    {
                        for(int32 J=0;J<Segments;++J)
                            StormArcs->UpdateInstanceTransform(K*Segments+J,Hidden,false,false,true);
                        DirtyArcs=true;
                    }
                    continue;
                }
                ArcsNow|=Bit;
                if (!NewVolley && (VisibleArcs&Bit)) continue;
                int32 Slot=K*Segments;
                DirtyArcs=true;
                const FVector Base=StrikeLocation(K);
                FRandomStream Zig(StormSeed+StormVolley*127+K);
                TArray<FVector,TInlineAllocator<6>> Spine;
                for(int32 J=0;J<=5;++J)
                {
                    const float Offset=J==0?0.f:1.f;
                    Spine.Add(Base+FVector(Zig.FRandRange(-48,48)*Offset,Zig.FRandRange(-48,48)*Offset,J*120));
                }
                auto Segment=[&](FVector A,FVector B,float Width)
                {
                    const FVector Axis=B-A;
                    
                    StormArcs->UpdateInstanceTransform(Slot++,FTransform(FRotationMatrix::MakeFromZ(Axis).ToQuat(),(A+B)*.5,FVector(Width*1.6f,Width*1.6f,Axis.Size()*.0108f)),true,false,true);
                };
                for(int32 J=1;J<Spine.Num();++J)
                {
                    Segment(Spine[J-1],Spine[J],.072f);
                    if(J%2==0)
                    {
                        const FVector Elbow=Spine[J]+FVector(Zig.FRandRange(-90,90),Zig.FRandRange(-85,85),-36);
                        Segment(Spine[J],Elbow,.044f);
                        Segment(Elbow,Elbow+FVector(18,-22,-54),.025f);
                    }
                }
            }
            if (DirtyWarnings) StormWarnings->MarkRenderStateDirty();
            if (DirtyArcs) StormArcs->MarkRenderStateDirty();
            VisibleWarnings=WarningsNow;
            VisibleArcs=ArcsNow;
            ShowWarnings=WarningsNow!=0;
            ShowBolts=ArcsNow!=0;
        }
    }
    const bool bRain = Beat == ELichRainBeat::Rain;
    const float TargetGain = bLastStand ? (bRain ? .92f : .24f) : (bRain ? .46f : .08f);
    ThunderGain = FMath::FInterpTo(ThunderGain, TargetGain, GetWorld()->GetDeltaSeconds(), TargetGain < ThunderGain ? 36.f : 7.f);
    if (DistantRumble.IsValid()) DistantRumble->SetVolumeMultiplier(bLastStand ? ThunderGain : ThunderGain*.36f);
    ThunderVoices.RemoveAllSwap([this](const TWeakObjectPtr<UAudioComponent>& Entry)
    {
        UAudioComponent* Voice = Entry.Get();
        if (!Voice || !Voice->IsPlaying()) return true;
        Voice->SetVolumeMultiplier(ThunderGain);
        return false;
    });
    StormWarnings->SetVisibility(ShowWarnings);
    StormArcs->SetVisibility(ShowBolts);
}
