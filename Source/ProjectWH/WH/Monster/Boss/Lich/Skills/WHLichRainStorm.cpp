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
#include "WH/PCG/RoomTraps/WHTrapDamageEffect.h"

namespace
{
constexpr float StrikeRadius = 25.f;
constexpr float LightningWarningLeadSeconds = .52f;
constexpr float LockLead = .50f;
constexpr float FinaleLead = 1.f;
constexpr float StrikeSpread = .37f;
constexpr float ArcLife = .10f;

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

FVector AWHLichRainFinale::StrikeLocation(int32 Index) const
{
    if (Index==StormSites.Num()) return StormTracked;
    return StormSites[Index];
}

void AWHLichRainFinale::PickStormSites()
{
    StormSites.Reset();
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
    const auto InPassage=[&](const FVector2D& Point)
    {
        const double Along=FMath::Clamp(FVector2D::DotProduct(Point-Center,Route)/FMath::Max(1.,Route.SizeSquared()),0.,1.);
        return (Point-Center-Along*Route).SizeSquared()<FMath::Square(StrikeRadius+95.);
    };
    for (int32 Band=0;Band<3;++Band)
    {
        for (int32 I=0;I<BandCounts[Band];++I)
        {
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
                if (InPassage(Candidate)) continue;
                const FVector World=Arena.TransformPosition(FVector(Candidate,0));
                double Separation=TNumericLimits<double>::Max();
                for (const FVector& Other : StormSites)
                    Separation=FMath::Min(Separation,FVector::DistSquared2D(Other,World));
                if (Separation>BestSeparation) {Site=Candidate;BestSeparation=Separation;}
                if (Separation>=FMath::Square(2.*StrikeRadius)) break;
            }
            if (BestSeparation<0. && InPassage(Site)) continue;
            StormSites.Add(Arena.TransformPosition(FVector(Site,0)));
        }
    }
}

void AWHLichRainFinale::UpdateStorm(float Age,const TArray<ACharacter*>& Players)
{
    const float Last = RainSeconds-FinaleLead;
    if (StormStrikeTime<0.f || (bStrikeSpent && Age>=StormStrikeTime+StrikeSpread+ArcLife && StormStrikeTime+1.f<=Last+.001f))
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
        const auto Inside = [&](const FVector& Center)
        {
            const auto* Capsule=Player->GetCapsuleComponent();
            return FVector::Dist2D(Player->GetActorLocation(),Center)<=StrikeRadius
                && FMath::Abs(Player->GetActorLocation().Z-Center.Z)<Capsule->GetScaledCapsuleHalfHeight()+220.f;
        };
        bool bHit=false;
        for(int32 I=0;I<Count && !bHit;++I) bHit=(Due&(uint64(1)<<I)) && Inside(StrikeLocation(I));
        if (!bHit) continue;
        auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Player);
        if (!ASC || FWHCombatStatics::IsInvulnerable(ASC) || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging")))) continue;
        StormVictims.Add(Player);
        auto Context=ASC->MakeEffectContext();
        Context.AddInstigator(Cast<APawn>(GetOwner()),GetOwner());
        FGameplayEffectSpec Spec(GetDefault<UWHTrapDamageEffect>(),Context,1);
        Spec.SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Trap.Damage")),Spell->StormDamage);
        ASC->ApplyGameplayEffectSpecToSelf(Spec);
    }
}

float AWHLichRainFinale::MarshRadius(float Age) const
{
    const FVector Local=GetActorTransform().InverseTransformPosition(GetOwner()->GetActorLocation());
    const float Far=FVector2D(Extent.X+FMath::Abs(Local.X),Extent.Y+FMath::Abs(Local.Y)).Size()*1.15f+60.f;
    const float Pull=FMath::SmoothStep(RainSeconds-FMath::Min(2.3f,RainSeconds*.32f),RainSeconds,Age);
    return Far*FMath::Square(1.f-Pull);
}

bool AWHLichRainFinale::IsOnMarsh(const FVector& Feet) const
{
    const auto* GS=GetWorld()->GetGameState();
    if (!GS || !GetOwner() || StartTime<0 || Beat>=ELichRainBeat::Fire) return false;
    const float Age=GS->GetServerWorldTimeSeconds()-StartTime;
    if (Age<.12f || Age>=RainSeconds) return false;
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
            if (!(PendingNearThunder & (uint64(1) << I))) { DistantStrike = I; break; }
    }
    for (int32 I = 0; I < Count; ++I)
    {
        const uint64 Bit = uint64(1) << I;
        if (!(PendingNearThunder & Bit) && I != DistantStrike) continue;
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

void AWHLichRainFinale::RenderStorm(float Age)
{
    const bool Active = Age<RainSeconds && Beat<ELichRainBeat::Fire && GetOwner() && Extent.GetMin()>0;
    StormInk->SetVisibility(Active);
    bool ShowWarnings=false,ShowBolts=false;
    if (Active)
    {
        if (!MarshMID)
        {
            MarshMID=StormInk->CreateDynamicMaterialInstance(0);
            StormInk->AddInstance(FTransform(FQuat::Identity,FVector(0,0,7),FVector(Extent.X*.02,Extent.Y*.02,1)));
        }
        const FVector Center=GetOwner()->GetActorLocation();
        const float Pull=FMath::SmoothStep(RainSeconds-FMath::Min(2.3f,RainSeconds*.32f),RainSeconds,Age);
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
                if (Elapsed>=-LightningWarningLeadSeconds && Elapsed<0)
                {
                    WarningsNow|=Bit;
                    if (K == Count-1 && HeardVolley != StormVolley && Beat == ELichRainBeat::Rain &&
                        IsValid(StormTarget) && StormTarget->IsLocallyControlled())
                    {
                        HeardVolley = StormVolley;
                        TrackedAudio->SetVolumeMultiplier(.68f);
                        TrackedAudio->SetPitchMultiplier(1.3f);
                        TrackedAudio->Play();
                        TrackedAudio->FadeOut(FMath::Clamp(-Elapsed,.06f,.4f),0.f);
                    }
                    if (NewVolley || !(VisibleWarnings&Bit) || K==Count-1)
                    {
                        FVector WarningPosition = StrikeLocation(K);
                        WarningPosition.Z = FMath::Max(WarningPosition.Z + 4., GetMarshSurfaceZ() + 1.);
                        const FTransform Mark(FQuat::Identity,WarningPosition,FVector(StrikeRadius*.02f,StrikeRadius*.02f,1));
                        StormWarnings->UpdateInstanceTransform(K,Mark,true,false,true);
                        DirtyWarnings=true;
                    }
                }
                else if (VisibleWarnings&Bit)
                {
                    StormWarnings->UpdateInstanceTransform(K,Hidden,false,false,true);
                    DirtyWarnings=true;
                }
                if (Elapsed<0 || Elapsed>=ArcLife)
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
    const float TargetGain = Beat != ELichRainBeat::Rain ? .08f : (TrackedAudio->IsPlaying() ? .16f : .46f);
    ThunderGain = FMath::FInterpTo(ThunderGain, TargetGain, GetWorld()->GetDeltaSeconds(), TargetGain < ThunderGain ? 36.f : 7.f);
    if (DistantRumble.IsValid()) DistantRumble->SetVolumeMultiplier(ThunderGain*.36f);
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
