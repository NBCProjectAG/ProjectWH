#include "WHLichRoyalSeal.h"
#include "WHLichDeadWave.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "ProceduralMeshComponent.h"
#include "Components/AudioComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "WHLichOrb.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/PCG/RoomTraps/WHTrapDamageEffect.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"

UWHLichRoyalSeal::UWHLichRoyalSeal()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    SetIsReplicatedByDefault(true);
    Range = 5000.f;
    Cost = 1.5f;
}

void UWHLichRoyalSeal::BeginPlay()
{
    Super::BeginPlay();
    Wave = GetOwner()->FindComponentByClass<UWHLichDeadWave>();
    Spells = GetOwner()->FindComponentByClass<UWHLichOrbCast>();
    Refresh();
}

double UWHLichRoyalSeal::Clock() const
{
    const auto* State = GetWorld()->GetGameState();
    return State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

bool UWHLichRoyalSeal::CanPlanFor_Implementation(APawn* Target) const
{
    return IsValid(Target) && Strike && Sigil && Spells && Spells->CanUsePreTransformMagic() && Radii.X > 0 && Radii.Y > Radii.X && Radii.Z > Radii.Y
        && !IsSkillRunning_Implementation() && Clock() >= ReadyAt
        && FVector::DistSquared2D(GetOwner()->GetActorLocation(),Target->GetActorLocation()) <= FMath::Square(Radii.Z);
}

bool UWHLichRoyalSeal::StartSkill_Implementation(APawn* Target)
{
    auto* Boss = Cast<ACharacter>(GetOwner());
    if (!Boss || !Boss->HasAuthority() || !CanPlanFor(Target) || !Spells->CanChooseSpell()) return false;
    const FVector Center = Boss->GetActorLocation();
    const FVector Feet = Center - FVector::UpVector * Boss->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    FCollisionQueryParams FloorQuery(SCENE_QUERY_STAT(LichRoyalSealFloor), false, Boss);
    FHitResult Floor;
    CastState.Ground = Feet;
    if (GetWorld()->LineTraceSingleByChannel(Floor, Center, Feet - FVector::UpVector * 500.f, ECC_Visibility, FloorQuery)
        && Floor.ImpactNormal.Z >= .6f && !Cast<APawn>(Floor.GetActor()))
    {
        CastState.Ground = Floor.ImpactPoint;
    }
    CastState.Start = Clock();
    ReadyAt = CastState.Start + Cooldown;
    NextBurst = 0;
    bFinalStrike = false;
    Spells->PlayCast(Strike, Strike->GetPlayLength() * (2.f/3.f) / Warning);
    Refresh();
    Boss->ForceNetUpdate();
    return true;
}

void UWHLichRoyalSeal::Refresh()
{
    const bool Active = IsSkillRunning_Implementation();
    SetComponentTickEnabled(Active);
    if (!Active || GetNetMode() == NM_DedicatedServer || !Sigil)
    {
        HideEruption();
        if (Mark) Mark->SetVisibility(false);
        return;
    }
    if (!Mark)
    {
        Mark = NewObject<UDecalComponent>(GetOwner());
        Ink = UMaterialInstanceDynamic::Create(Sigil, Mark);
        Mark->SetDecalMaterial(Ink);
        Mark->SetFadeScreenSize(0.f);
        Mark->RegisterComponent();
    }
    Mark->DecalSize = FVector(120, Radii.Z, Radii.Z);
    Mark->SetWorldLocationAndRotation(CastState.Ground, FRotator(-90,0,0));
    Mark->MarkRenderStateDirty();
    Ink->SetScalarParameterValue(TEXT("Inner"), Radii.X/Radii.Z);
    Ink->SetScalarParameterValue(TEXT("Middle"), Radii.Y/Radii.Z);
    Ink->SetScalarParameterValue(TEXT("Phase"), 0);
    Ink->SetScalarParameterValue(TEXT("CoreImpact"), -1.f);
    Mark->SetVisibility(true);
}

void UWHLichRoyalSeal::HitBand(int32 Band)
{
    const double Inner = Band ? Radii[Band-1] : 0.;
    const float Multipliers[] = {InnerDamageMultiplier, MiddleDamageMultiplier, OuterDamageMultiplier};
    const float BandDamage = Damage * Multipliers[Band];
    for (auto It=GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        auto* Player = It->Get() ? Cast<ACharacter>(It->Get()->GetPawn()) : nullptr;
        if (!Player) continue;
        const FVector Offset = Player->GetActorLocation() - CastState.Ground;
        const double Distance = Offset.Size2D();
        if ((Band && Distance <= Inner) || Distance > Radii[Band] ||
            FMath::Abs(Offset.Z - Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()) > 120.) continue;
        auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Player);
        if (!ASC || FWHCombatStatics::IsInvulnerable(ASC) ||
            ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"))) ||
            ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) continue;
        auto Context = ASC->MakeEffectContext();
        Context.AddInstigator(GetOwner(),GetOwner());
        FGameplayEffectSpec Spec(GetDefault<UWHTrapDamageEffect>(),Context,1.f);
        Spec.SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Trap.Damage")), BandDamage);
        ASC->ApplyGameplayEffectSpecToSelf(Spec);
    }
}

void UWHLichRoyalSeal::TickComponent(float Dt,ELevelTick Tick,FActorComponentTickFunction* Fn)
{
    Super::TickComponent(Dt,Tick,Fn);
    const double Age = FMath::Max(0., Clock()-CastState.Start);
    const double Phase = Age < Warning ? Age/Warning : 1.+(Age-Warning)/Interval;
    if (Ink) Ink->SetScalarParameterValue(TEXT("Phase"),Phase);
    if (GetNetMode() != NM_DedicatedServer) UpdateEruption(Age);
    if (!GetOwner()->HasAuthority()) return;
    const auto* Boss = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Boss || Boss->IsDead() || Spells->bHeavyStaggerActive) { CancelSkill_Implementation(); return; }
    const double Windup = FMath::Min(.65, double(Interval)*.75);
    if (!bFinalStrike && Age >= Warning+2.*Interval-Windup)
    {
        bFinalStrike = true;
        Spells->FinishCast();
        Spells->PlayCast(Strike, Strike->GetPlayLength()*(2.f/3.f)/Windup);
    }
    while (NextBurst < 3 && Age >= Warning + NextBurst*Interval) {
        HitBand(2 - NextBurst);
        ++NextBurst;
    }
    if (Age >= Warning + 2.*Interval + .8) CancelSkill_Implementation();
}

void UWHLichRoyalSeal::CancelSkill_Implementation()
{
    if (!GetOwner()->HasAuthority() || !IsSkillRunning_Implementation()) return;
    CastState.Start = -1.;
    Refresh();
    const auto* Boss = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (Spells && Boss && !Boss->IsDead() && !Spells->bHeavyStaggerActive) Spells->FinishCast();
    GetOwner()->ForceNetUpdate();
}

void UWHLichRoyalSeal::EndPlay(const EEndPlayReason::Type Reason)
{
    HideEruption();
    if (Tide) Tide->DestroyComponent();
    if (Mark) Mark->DestroyComponent();
    Super::EndPlay(Reason);
}

void UWHLichRoyalSeal::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHLichRoyalSeal, CastState);
}

void UWHLichRoyalSeal::HideEruption()
{
    if (Tide) Tide->SetVisibility(false);
    ClearCoreBurst();
    if (Voices) Voices->Stop();
    Voices = nullptr;
    VisibleBand = HeardWarning = HeardBurst = INDEX_NONE;
}

void UWHLichRoyalSeal::UpdateEruption(float Age)
{
    // Negative local time is the anticipation. Each burst follows the server's damage clock.
    constexpr float RiseLead = .55f;
    const int32 Beat = FMath::Clamp(FMath::FloorToInt((Age-Warning+RiseLead)/Interval),0,2);
    const float Local = Age - Warning - Beat*Interval;

    const FVector Origin = CastState.Ground;
    const auto* Listener = UGameplayStatics::GetPlayerPawn(this, 0);
    const bool InEarshot = Listener && FVector::DistSquared2D(Listener->GetActorLocation(), Origin) < FMath::Square(Radii.Z+800.);
    if (Beat != HeardWarning && Local >= -RiseLead && Local < -.15f)
    {
        HeardWarning = Beat;
        if (Breath && InEarshot) Voices = UGameplayStatics::SpawnSound2D(this, Breath, .34f + .10f * Beat, .86f + .07f * Beat, FMath::Max(0.f, Local + RiseLead));
    }
    if (Local >= -.15f && Voices) { Voices->FadeOut(.055f, 0.f); Voices=nullptr; }
    const float Elapsed = Age - Warning;
    const int32 Burst = FMath::Clamp(FMath::FloorToInt(Elapsed/Interval),0,2);
    const float T = Elapsed - Burst*Interval;
    if (T >= 0 && Burst != HeardBurst)
    {
        HeardBurst = Burst;
        if (Burst == 2 && CoreExplosion && T < .25f)
        {
            for (UNiagaraSystem* Layer : CoreShockwaves)
            {
                if (!Layer) continue;
                if (auto* Shock = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Layer, Origin + FVector::UpVector * 6.f, FRotator(90.f, 0.f, 0.f)))
                {
                    FTimerHandle StopShock;
                    GetWorld()->GetTimerManager().SetTimer(StopShock, Shock, &UNiagaraComponent::Deactivate, .8f, false);
                }
            }
            for (const float Yaw : {0.f, 75.f})
            {
                auto* FX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, CoreExplosion, Origin, FRotator(0.f, Yaw, 0.f), FVector::OneVector, true, false);
                if (!FX) continue;
                if (Yaw != 0.f)
                {
                    // Draw the secondary smoke behind the primary flash from every viewing angle.
                    FX->SetTranslucentSortPriority(-1);
                    for (const FName Emitter : {FName(TEXT("Base")), FName(TEXT("Base001")), FName(TEXT("Refraction"))})
                    {
                        FX->SetEmitterEnable(Emitter, false);
                    }
                }
                // The stock emitters are authored for a demo loop. Allow a single burst and let its smoke finish.
                FX->SetCustomPrimitiveDataFloat(0, Radii.X);
                FX->SetCustomPrimitiveDataFloat(1, GetWorld()->GetTimeSeconds() - T);
                // Anchor particle expansion to the same ground point as the damage and decal.
                FX->SetCustomPrimitiveDataVector3(2, Origin);
                const double Extent = FMath::Max(1800., Radii.X + 200.);
                FX->SetSystemFixedBounds(FBox(FVector(-Extent,-Extent,-350),FVector(Extent,Extent,3200)));
                // Only the smoke and fireball layers belong to the central plume.
                for (const FName Emitter : {FName(TEXT("SparksFloat")), FName(TEXT("BaseWave")), FName(TEXT("Particle_Emitter")), FName(TEXT("Particle_Emitter001")), FName(TEXT("Particle_Emitter002"))})
                {
                    FX->SetEmitterEnable(Emitter, false);
                }
                FX->Activate();
                // Skip the stock emitter delay; the material still starts its rise at the actual ground-impact time.
                FX->AdvanceSimulation(15, 1.f / 30.f);

                FTimerHandle StopEmission;
                GetWorld()->GetTimerManager().SetTimer(StopEmission, FX, &UNiagaraComponent::Deactivate, 1.15f, false);
            }
        }
        USoundBase* Sound = RingBurstSounds.IsValidIndex(Burst) && RingBurstSounds[Burst]
            ? RingBurstSounds[Burst].Get() : Rupture.Get();
        if (T < .18f && Sound && InEarshot) UGameplayStatics::PlaySound2D(this, Sound, .8f, 1.f, T);
    }
    if (Burst == 2 && (CoreExplosion || (CoreSmoke && CoreRingMesh)))
    {
        if (Ink && CoreExplosion) Ink->SetScalarParameterValue(TEXT("CoreImpact"), T);
        if (Tide) Tide->SetVisibility(false);
        constexpr float Duration = .78f;
        if (T < Duration && CoreRingMesh) UpdateCoreBurst(Origin, FMath::Clamp(T / Duration, 0.f, 1.f));
        else ClearCoreBurst();
        return;
    }
    if (!Wave || !Wave->Mist) return;
    if (!Tide)
    {
        Tide = NewObject<UProceduralMeshComponent>(GetOwner());
        Tide->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Tide->SetCanEverAffectNavigation(false);
        Tide->SetCastShadow(false);
        Tide->SetMaterial(0,RisingMist ? RisingMist.Get() : Wave->Mist.Get());
        Tide->RegisterComponent();
    }
    const int32 Ring = 2-Burst;
    if (VisibleBand != Ring)
    {
        Tide->SetWorldLocation(Origin);
        BuildTideBand(Ring);
        VisibleBand = Ring;
    }

    const float Duration = Burst==2 ? .78f : Interval-FMath::Clamp(QuietGap,.02f,Interval*.5f);
    const bool Showing = T>=0 && T<Duration;
    Tide->SetVisibility(Showing);
    if (!Showing) return;
    const float Life = T / Duration;
    const float Rise = FMath::SmoothStep(0.f,.15f,Life);
    const float Sink = 1.f-FMath::SmoothStep(.55f,1.f,Life);
    // Grow only in Z. Both radial edges stay on the actual damage boundaries.
    Tide->SetWorldScale3D(FVector(1,1,FMath::Max(.002f,Rise*Sink)));
}

void UWHLichRoyalSeal::ClearCoreBurst()
{
    for (UMaterialBillboardComponent* Cloud : CoreClouds)
    {
        if (Cloud) Cloud->DestroyComponent();
    }
    CoreClouds.Reset();
    if (CoreShock) CoreShock->DestroyComponent();
    CoreShock = nullptr;
    ShockInk = nullptr;
}

void UWHLichRoyalSeal::UpdateCoreBurst(const FVector& Origin, float Life)
{
    // XY is the direction of each plume. Z sets its width relative to the damage radius.
    static const FVector Plumes[] = {
        {0,0,.38}, {-.39,.18,.29}, {.31,.24,.31}, {.17,-.42,.27}, {-.24,-.30,.24}
    };
    if (!CoreShock)
    {
        CoreShock = NewObject<UStaticMeshComponent>(GetOwner());
        CoreShock->SetStaticMesh(CoreRingMesh);
        CoreShock->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        CoreShock->SetCanEverAffectNavigation(false);
        CoreShock->SetCastShadow(false);
        CoreShock->RegisterComponent();
        ShockInk = CoreShock->CreateAndSetMaterialInstanceDynamic(0);
    }
    if (!CoreExplosion && CoreSmoke && CoreClouds.IsEmpty())
    {
        for (const FVector& Plume : Plumes)
        {
            auto* Cloud = NewObject<UMaterialBillboardComponent>(GetOwner());
            Cloud->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Cloud->SetCanEverAffectNavigation(false);
            Cloud->SetCastShadow(false);
            auto* Material = UMaterialInstanceDynamic::Create(CoreSmoke, Cloud);
            const float Width = Radii.X * Plume.Z;
            Cloud->AddElement(Material, nullptr, false, Width, Width, nullptr);
            Cloud->RegisterComponent();
            CoreClouds.Add(Cloud);
        }
    }
    const float Travel = 1.f-FMath::Pow(1.f-Life,3.f);
    const FVector Bounds = CoreRingMesh->GetBounds().BoxExtent;
    // The brightest part of M_SealShockRim sits at 92.3% of the mesh radius.
    const float RingTravel = FMath::SmoothStep(0.f, .43f, Life);
    const float RingScale = FMath::Lerp(.045f,1.f,RingTravel)*Radii.X / (.923f * FMath::Max(Bounds.Y,1.));
    CoreShock->SetWorldLocationAndRotation(Origin + FVector::UpVector*6.f, FRotator(90.f,0,0));
    CoreShock->SetWorldScale3D(FVector(.12f*RingScale,RingScale,RingScale));
    if (ShockInk) ShockInk->SetScalarParameterValue(TEXT("Life"), Life);
    for (int32 I=0; I<CoreClouds.Num(); ++I)
    {
        const FVector& Plume = Plumes[I];
        const float Age = FMath::Clamp((Life-.024f*I)/(1.f-.024f*I),0.f,1.f);
        const float Lift = FMath::Sqrt(Age);
        FVector Offset = FVector(Plume.X,Plume.Y,0)*Radii.X*(.10f+.90f*Travel);
        Offset.Z = EruptionHeight*(I==0 ? .20f+1.32f*Lift : .14f+.64f*Lift);
        CoreClouds[I]->SetWorldLocation(Origin+Offset);
        auto* Mat = CastChecked<UMaterialInstanceDynamic>(CoreClouds[I]->GetMaterial(0));
        Mat->SetScalarParameterValue(TEXT("Life"), Age);
        Mat->SetScalarParameterValue(TEXT("Variant"), float(I));
    }
}

void UWHLichRoyalSeal::BuildTideBand(int32 Ring)
{
    constexpr int32 Sections = 160;
    constexpr int32 Rows = 12;
    const double Inner = Ring ? Radii[Ring-1] : 0.;
    const double Outer = Radii[Ring];
    TArray<FVector> Positions, Normals;
    TArray<int32> Indices;
    TArray<FLinearColor> Colors;
    auto AddVertex = [&](const FVector& Position)
    {
        Normals.Add(FVector::ZeroVector);
        const bool bCenterBurst = Ring == 0;
        const float RadialFraction = float(Position.Size2D() / FMath::Max(Outer, 1.0));
        // R drives the regular wave. G selects the final plume; B tracks its radial falloff.
        Colors.Emplace(FMath::Clamp(float(Position.Z/EruptionHeight),0.f,1.f),
            bCenterBurst ? 1.f : 0.f, FMath::Clamp(RadialFraction, 0.f, 1.f), 1.f);
        return Positions.Add(Position);
    };
    auto AddTriangle = [&](int32 A, int32 B, int32 C)
    {
        const FVector Normal = FVector::CrossProduct(Positions[B]-Positions[A],Positions[C]-Positions[A]);
        Normals[A]+=Normal; Normals[B]+=Normal; Normals[C]+=Normal;
        Indices.Append({A,C,B});
    };
    // A single folded surface covers the entire annulus, including its rim walls.
    // The last burst closes with a triangle fan so the central disk has no hole.
    int32 Previous = INDEX_NONE;
    const int32 Center = Inner==0. ? AddVertex(FVector(0,0,.58*EruptionHeight)) : INDEX_NONE;
    for (int32 J = Inner>0. ? -1 : 1; J<=Rows+1; ++J)
    {
        const int32 Start = Positions.Num();
        const double U = FMath::Clamp(double(J)/Rows,0.,1.);
        const double R = FMath::Lerp(Inner,Outer,U);
        for (int32 I=0; I<Sections; ++I)
        {
            const double A=2.*PI*I/Sections;
            const double Swell=.12*FMath::Sin(3*A+5*U)+.085*FMath::Sin(7*A-8*U+.7*Ring)
                              +.05*FMath::Cos(13*A+4*U);
            const double CenterBlend = Inner>0. ? 1. : FMath::SmoothStep(0.,.42,U);
            const double Fold = .58+CenterBlend*(.16+.14*FMath::Sin(8*U+2*FMath::Sin(3*A))+Swell);
            const double Z = (J<0 || J>Rows) ? 0. : EruptionHeight*Fold;
            AddVertex(FVector(R*FMath::Cos(A),R*FMath::Sin(A),Z));
        }
        for (int32 I=0; I<Sections; ++I)
        {
            const int32 Next=(I+1)%Sections;
            if (Previous==INDEX_NONE)
            {
                if (Center!=INDEX_NONE) AddTriangle(Center,Start+I,Start+Next);
            }
            else
            {
                AddTriangle(Previous+I,Start+I,Start+Next);
                AddTriangle(Previous+I,Start+Next,Previous+Next);
            }
        }
        Previous=Start;
    }
    for (FVector& Normal:Normals) Normal.Normalize();
    Tide->CreateMeshSection_LinearColor(0,Positions,Indices,Normals,{}, Colors, {},false);
}
