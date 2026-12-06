#include "WHLichRainFinale.h"
#include "TimerManager.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundConcurrency.h"
#include "WHLichOrb.h"
#include "WH/Monster/Boss/Lich/Movement/WHLichFacing.h"
#include "WH/Monster/Boss/Lich/AI/WHLichCombatAI.h"
#include "WH/Monster/Boss/Shared/WHChampionArena.h"
#include "WH/Monster/Banshee/WHBansheeCursedRain.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/Monster/Banshee/WHBansheeRainDebuff.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "ProceduralMeshComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Net/UnrealNetwork.h"

namespace
{
constexpr float Warn=1.2f, BeamAimLockSeconds=.6f, Fire=2.f;
constexpr float MouthLength = 78.f;
constexpr float StreamRadius = 42.f;
constexpr float ShellLifetime = .23f;

// A reusable section gives the jet a narrow throat and a shoulder that swells under pressure.
void BuildJetMouth(UProceduralMeshComponent& Mesh)
{
    constexpr int32 Rings = 12, Sides = 32;
    TArray<FVector> Points, Normals;
    TArray<FVector2D> UVs;
    TArray<int32> Indices;
    for (int32 I = 0; I <= Rings; ++I)
    {
        const float Z = float(I) / Rings;
        const float Radius = FMath::Lerp(5.f, StreamRadius, FMath::SmoothStep(0.f, .83f, Z)) +
            4.f * FMath::Sin(PI * Z) * Z;
        for (int32 J = 0; J <= Sides; ++J)
        {
            const float U = float(J) / Sides;
            const FVector Out(FMath::Cos(2.f * PI * U), FMath::Sin(2.f * PI * U), 0.f);
            Points.Add(Out * Radius + FVector::UpVector * (MouthLength * Z));
            Normals.Add(Out);
            UVs.Emplace(U, Z);
            if (I < Rings && J < Sides)
            {
                const int32 A = I * (Sides + 1) + J, B = A + Sides + 1;
                Indices.Append({A, B, A + 1, A + 1, B, B + 1});
            }
        }
    }
    Mesh.CreateMeshSection_LinearColor(0, Points, Indices, Normals, UVs, {}, {}, false);
}
// Torn strips grow from the rear arc of the charging shell and peel along the shot axis.
void BuildTornRim(UProceduralMeshComponent& Mesh)
{
    constexpr int32 Strips = 18, Steps = 7;
    TArray<FVector> Points;
    TArray<int32> Indices;
    TArray<FVector2D> UVs;
    FRandomStream Rng(1709);
    for (int32 Blade = 0; Blade < Strips; ++Blade)
    {
        const float Angle = (Blade + Rng.FRandRange(-.15f,.15f)) * 2.f * PI / Strips;
        const float Reach = Rng.FRandRange(37.f, 76.f);
        const float Spread = Rng.FRandRange(9.f, 29.f);
        const float Twist = Rng.FRandRange(-.18f,.18f);
        const int32 Base = Points.Num();
        for (int32 J = 0; J <= Steps; ++J)
        {
            const float T = float(J) / Steps;
            const float Phi = Angle + Twist * T;
            const FVector Out(FMath::Cos(Phi), FMath::Sin(Phi), 0);
            const FVector Tangent(-Out.Y, Out.X, 0);
            const float Width = 8.8f * (1.f - T) + 5.4f * FMath::Sin(PI*T);
            const FVector Center = Out * (20.f + 21.f * FMath::Sin(.65f*PI*T) + Spread*T) +
                FVector::UpVector * (9.f + Reach * T);
            // Closed diamond cross section: raised outer ridge and recessed inner facet.
            Points.Add(Center - Tangent*Width);
            Points.Add(Center + Out*(Width*.48f));
            Points.Add(Center + Tangent*Width);
            Points.Add(Center - Out*(Width*.34f));
            Points.Add(Center - Tangent*Width);
            UVs.Append({FVector2D(0,T),FVector2D(.25f,T),FVector2D(.5f,T),FVector2D(.75f,T),FVector2D(1,T)});
            if (J < Steps)
                for (int32 Side=0; Side<4; ++Side)
                {
                    const int32 V = Base + 5*J + Side;
                    Indices.Append({V,V+5,V+1,V+1,V+5,V+6});
                }
        }
    }
    Mesh.CreateMeshSection_LinearColor(1,Points,Indices,{},UVs,{},{},false);
}
// Interleave azimuth sectors so each short volley scatters across the surface.
void UpdateImpactMotes(UInstancedStaticMeshComponent& Mesh, float Age, float Strength)
{
    constexpr int32 Count = 28;
    TArray<FTransform> Poses;
    Poses.Reserve(Count);
    for (int32 I = 0; I < Count; ++I)
    {
        const float Cycle = .60f + .20f*FMath::Frac(I*.382f);
        const float Elapsed = Age - FMath::Frac(I*.618f)*.20f;
        const float Loop = FMath::Max(0.f,Elapsed) / Cycle;
        const float Phase = FMath::Frac(Loop);
        const float Angle = I*2.39996f + FMath::FloorToFloat(Loop)*1.47f;
        const FVector Out(FMath::Cos(Angle),FMath::Sin(Angle),0);
        const float Reach = 110.f + 105.f*FMath::Frac(.31f+I*.731f);
        const float Height = 18.f + 79.f*FMath::Frac(.43f+I*.617f);
        const float Time = 1.f-FMath::Square(1.f-Phase);
        const FVector Position = Out*(12.f+Reach*Time) +
            FVector::UpVector*(4.f+4.f*Height*Phase*(1.f-Phase));
        const FVector Velocity = Out*(2.f*Reach*(1.f-Phase)) +
            FVector::UpVector*(4.f*Height*(1.f-2.f*Phase));
        const float Fade = Strength*FMath::SmoothStep(0.f,.07f,Phase)*(1.f-FMath::SmoothStep(.56f,1.f,Phase));
        const float Width = (.024f+.031f*FMath::Frac(I*.577f))*Fade;
        Poses.Emplace(FRotationMatrix::MakeFromZ(Velocity).ToQuat(),Position,FVector(Width,Width,Width*(2.8f-1.4f*Phase)));
    }
    if (Mesh.GetInstanceCount()==0) Mesh.AddInstances(Poses,false,false,false);
    else Mesh.BatchUpdateInstancesTransforms(0,Poses,false,true,true);
}
// Speed near the caster matters for dodging. Let long arena beams finish filling promptly.
float BeamTravel(float Age, float Distance, bool bLastStand)
{
    if (bLastStand) return Distance * FMath::SmoothStep(0.f, .85f, Age);
    return FMath::Clamp(Age * 3800.f + Distance * FMath::SmoothStep(.12f, .40f, Age), 0.f, Distance);
}
bool LivingPlayer(ACharacter* P)
{
    auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(P);
    return IsValid(P) && P->IsPlayerControlled() && ASC &&
        !ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")));
}
}

AWHLichRainFinale::AWHLichRainFinale()
{
    bReplicates=true;
    bAlwaysRelevant=true;
    PrimaryActorTick.bCanEverTick=true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    static ConstructorHelpers::FObjectFinder<USoundWave> TrackedCue(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_TrackedCue"));
    static ConstructorHelpers::FObjectFinder<USoundWave> BeamGather(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_LichBeamCharge"));
    static ConstructorHelpers::FObjectFinder<USoundWave> BeamRelease(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_LichBeamBlast"));
    TrackedAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("TrackedLightningAudio"));
    BeamAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("RainFinaleAudio"));
    static ConstructorHelpers::FObjectFinder<USoundWave> BeamFlow(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_LichBeamFlow"));
    BeamFlowAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("BeamSustainAudio"));
    BeamFlowAudio->SetSound(BeamFlow.Object);
    for (auto* Audio : {TrackedAudio.Get(), BeamAudio.Get(), BeamFlowAudio.Get()})
    {
        Audio->SetupAttachment(GetRootComponent());
        Audio->bAutoActivate = false;
        Audio->bAllowSpatialization = false;
    }
    static ConstructorHelpers::FObjectFinder<USoundWave> Thunder1(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_LichThunder01"));
    static ConstructorHelpers::FObjectFinder<USoundWave> Thunder2(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_LichThunder02"));
    static ConstructorHelpers::FObjectFinder<USoundWave> Thunder3(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_LichThunder03"));
    static ConstructorHelpers::FObjectFinder<USoundWave> Thunder4(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_LichThunder04"));
    static ConstructorHelpers::FObjectFinder<USoundWave> Thunder5(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_LichThunder05"));
    static ConstructorHelpers::FObjectFinder<USoundWave> Sky1(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_LichThunderSky01"));
    static ConstructorHelpers::FObjectFinder<USoundWave> Sky2(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_LichThunderSky02"));
    SkyThunderSounds = {Sky1.Object, Sky2.Object};
    ThunderSounds = {Thunder1.Object, Thunder2.Object, Thunder3.Object, Thunder4.Object, Thunder5.Object};
    ThunderAttenuation = CreateDefaultSubobject<USoundAttenuation>(TEXT("ThunderDistance"));
    ThunderAttenuation->Attenuation.AttenuationShapeExtents = FVector(210.f);
    ThunderAttenuation->Attenuation.FalloffDistance = 3300.f;
    ThunderConcurrency = CreateDefaultSubobject<USoundConcurrency>(TEXT("ThunderVoices"));
    ThunderConcurrency->Concurrency.MaxCount = 2;
    ThunderConcurrency->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopOldest;
    ThunderConcurrency->Concurrency.VoiceStealReleaseTime = .22f;
    TrackedAudio->SetSound(TrackedCue.Object);
    GatherSound = BeamGather.Object;
    ReleaseSound = BeamRelease.Object;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Rain(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/MI_RainFinaleDrops"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Marker(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_RainFinaleHandWarning"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Spark(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_RainFinaleBeam"));
    static ConstructorHelpers::FObjectFinder<UNiagaraSystem> FX(TEXT("/Game/WH/Monster/VFX/Lich/Flick/NS_LichFlickFlash"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> BeamMotion(TEXT("/Game/WH/Monster/BP/Anima/Lich/Manny/A_Lich_RainBeam_Right"));
    BeamCastAnimation = BeamMotion.Object;
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Reach(TEXT("/Game/WH/Monster/Mesh/Lich/AbyssalReaper/A_Reaper_IdleToPalmReach"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Return(TEXT("/Game/WH/Monster/Mesh/Lich/AbyssalReaper/A_Reaper_PalmReach_ToIdle"));
    PalmReach = Reach.Object;
    PalmReturn = Return.Object;
    Drops=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ArenaRain"));
    Line=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BeamWarning"));
    Charge=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PalmCharge"));
    Core=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("VioletBeamCore"));
    MuzzleBurst = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MuzzleRupture"));
    for (UStaticMeshComponent* Part : TArray<UStaticMeshComponent*>{Drops,Line,Charge,Core,MuzzleBurst})
    {
        Part->SetupAttachment(RootComponent);
        Part->SetStaticMesh(Plane.Object);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
        Part->SetVisibility(false);
    }
    StormInk=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("StormInk"));
    StormWarnings=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("StormLightningWarnings"));
    StormArcs=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("StormLightning"));
    StormCeiling=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LastStandStormCeiling"));
    StormCeiling->SetupAttachment(RootComponent);
    StormCeiling->SetStaticMesh(Plane.Object);
    StormCeiling->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    StormCeiling->SetCanEverAffectNavigation(false);
    StormCeiling->SetCastShadow(false);
    StormCeiling->SetVisibility(false);
    StormCeiling->SetTranslucentSortPriority(-5);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> CloudMat(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_LastStandStormCeiling"));
    StormCeiling->SetMaterial(0,CloudMat.Object);
    CloudFlashes=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("LastStandCloudFlashes"));
    SkySeals=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("LastStandSkySeals"));
    SkyBeams=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("LastStandSkyBeams"));
    SkyRipples=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("LastStandImpactRipples"));
    SkyElectricity=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("LastStandRisingLightning"));
    for (auto* Part : {StormInk.Get(),StormWarnings.Get(),StormArcs.Get(),SkySeals.Get(),SkyBeams.Get(),SkyRipples.Get(),SkyElectricity.Get(),CloudFlashes.Get()})
    {
        Part->SetupAttachment(RootComponent);
        Part->SetStaticMesh(Sphere.Object);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
        Part->SetVisibility(false);
    }
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> InkMaterial(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_LichMarshWater"));
    StormInk->SetStaticMesh(Plane.Object);
    StormInk->SetMaterial(0,InkMaterial.Object);
    StormWarnings->SetStaticMesh(Plane.Object);
    StormWarnings->SetMaterial(0,Marker.Object);
    Drops->SetMaterial(0,Rain.Object);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Lane(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_RainFinaleLane"));
    Line->SetMaterial(0,Lane.Object);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Seal(TEXT("/Game/WH/Monster/VFX/Lich/BlackSpear/M_ReaperSpearSeal"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Barrage(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_LastStandSkyColumn"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Shaft(TEXT("/Engine/BasicShapes/Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> FlashMat(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_LastStandCloudFlash"));
    CloudFlashes->SetStaticMesh(Plane.Object);
    CloudFlashes->SetMaterial(0,FlashMat.Object);
    CloudFlashes->SetTranslucentSortPriority(-4);
    SkySeals->SetStaticMesh(Plane.Object);
    SkySeals->SetMaterial(0,Seal.Object);
    SkyBeams->SetStaticMesh(Shaft.Object);
    SkyBeams->SetMaterial(0,Barrage.Object);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Ripple(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_SkyImpactRipple"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Arc(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_SkyArcGradient"));
    SkyRipples->SetStaticMesh(Plane.Object);
    SkyRipples->SetMaterial(0,Ripple.Object);
    SkyRipples->SetNumCustomDataFloats(1);
    SkyRipples->SetTranslucentSortPriority(2);
    SkyElectricity->SetNumCustomDataFloats(1);
    SkyElectricity->SetStaticMesh(Shaft.Object);
    SkyElectricity->SetMaterial(0,Arc.Object);
    SkyElectricity->SetTranslucentSortPriority(3);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Light(TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial"));
    CounterBeam=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlayerCounterBeam"));
    ClashFlash=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BeamClashPoint"));
    for (auto* Part : {CounterBeam.Get(),ClashFlash.Get()})
    {
        Part->SetupAttachment(RootComponent);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
        Part->SetVisibility(false);
    }
    CounterBeam->SetStaticMesh(Shaft.Object);
    ClashFlash->SetStaticMesh(Sphere.Object);
    CounterBeam->SetMaterial(0,Light.Object);
    ClashFlash->SetMaterial(0,Light.Object);
    Charge->SetStaticMesh(Sphere.Object); Charge->SetMaterial(0,Spark.Object);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder"));
    Core->SetStaticMesh(Cylinder.Object); Core->SetMaterial(0,Spark.Object);
    MuzzleBurst->SetStaticMesh(Sphere.Object);
    MuzzleBurst->SetMaterial(0, Spark.Object);
    JetMouth = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("PressureJetMouth"));
    JetMouth->SetupAttachment(RootComponent);
    JetMouth->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    JetMouth->SetCanEverAffectNavigation(false);
    JetMouth->SetCastShadow(false);
    JetMouth->SetVisibility(false);
    ContactBurst = CreateDefaultSubobject<UNiagaraComponent>(TEXT("GroundContactBurst"));
    ContactBurst->SetupAttachment(RootComponent);
    ContactBurst->SetAutoActivate(false);
    ContactBurst->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    static ConstructorHelpers::FObjectFinder<UNiagaraSystem> ImpactFX(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/ContactExplosion/Niagara/NS_ImpactExplosion2"));
    ContactBurst->SetAsset(ImpactFX.Object);
    ContactMotes = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RadialContactMotes"));
    ContactMotes->SetupAttachment(RootComponent);
    ContactMotes->SetStaticMesh(Sphere.Object);
    ContactMotes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ContactMotes->SetCanEverAffectNavigation(false);
    ContactMotes->SetCastShadow(false);
    ContactMotes->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> MoteMat(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_RainContactMotes"));
    ContactMotes->SetMaterial(0,MoteMat.Object);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> BoltSegment(TEXT("/Engine/BasicShapes/Cube"));
    StormArcs->SetStaticMesh(BoltSegment.Object);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Thunder(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_LichBlackThunder"));
    StormArcs->SetMaterial(0,Thunder.Object);
    StormInk->SetTranslucentSortPriority(-5);
    ContactVolume = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ContactPlumeVolume"));
    ContactVolume->SetupAttachment(RootComponent);
    ContactVolume->SetStaticMesh(Sphere.Object);
    ContactVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ContactVolume->SetCanEverAffectNavigation(false);
    ContactVolume->SetCastShadow(false);
    ContactVolume->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> VolumeMat(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_RainContactVolume"));
    ContactVolume->SetMaterial(0,VolumeMat.Object);

    Beam=CreateDefaultSubobject<UNiagaraComponent>(TEXT("Beam"));
    Beam->SetupAttachment(RootComponent); Beam->SetAutoActivate(false); Beam->SetAsset(FX.Object);
}
bool AWHLichRainFinale::Start(UWHLichOrbCast* Source, APawn* Target, bool bDesperation)
{
    bLastStand = bDesperation;
    auto* AI=GetOwner()->FindComponentByClass<UWHLichCombatAI>();
    if (!AI || !AI->CombatArena || !AI->CombatArena->Bounds || !Source->Rain) return false;
    const auto* Box=AI->CombatArena->Bounds.Get();
    SetActorRotation(FRotator(0,Box->GetComponentRotation().Yaw,0));
    Extent=FVector2D(Box->GetScaledBoxExtent());
    StormSeed=FMath::RandRange(1,1000000);
    Aim=Target; Spell=Source;
    RainSeconds=FMath::Max(Warn+1.f,Spell->Rain->Duration);
    GroggyTime=FMath::Max(.2f,Spell->FinaleGroggySeconds);
    StartTime=GetWorld()->GetGameState()->GetServerWorldTimeSeconds();
    auto* Boss=Cast<APawn>(GetOwner());
    const FTransform Transform=GetActorTransform();
    auto* Hands=GetWorld()->SpawnActorDeferred<AWHLichMarshHands>(AWHLichMarshHands::StaticClass(),Transform,Boss,Boss,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Hands) return false;
    Hands->Initialize(Spell->Rain,Spell->RainHandPullSpeed);
    Hands->Duration=RainSeconds;
    Hands->Radius=Extent.Size()+150.f;
    Hands->AttachToActor(this,FAttachmentTransformRules::KeepWorldTransform);
    UGameplayStatics::FinishSpawningActor(Hands,Transform);
    MarshHands=Hands;
    ForceNetUpdate(); return true;
}
FVector AWHLichRainFinale::Palm() const
{
    if (auto* C=Cast<ACharacter>(GetOwner()))
    {
        if (bLastStand)
            if (const auto* AI=C->FindComponentByClass<UWHLichCombatAI>())
                if (const auto* Reaper=AI->GetReaperVisual())
                {
                    // The axial spike between the blades, in the weapon bone's local space.
                    static const FVector ShaftTip(-0.09009, -0.46986, 49.39072);
                    return Reaper->GetSocketTransform(TEXT("Bip001-Prop1")).TransformPosition(ShaftTip);
                }
        const auto* Mesh = C->GetMesh();
        const FVector Wrist = Mesh->GetSocketLocation(TEXT("hand_r"));
        const FVector Knuckles = (Mesh->GetSocketLocation(TEXT("index_01_r")) +
            Mesh->GetSocketLocation(TEXT("pinky_01_r"))) * .5f;
        return FMath::Lerp(Wrist, Knuckles, .48f) + WHLichFacing::Forward(*C) * 1.f;
    }
    return GetActorLocation();
}
void AWHLichRainFinale::ClearHands()
{
    if (MarshHands.IsValid()) MarshHands->Destroy();
    MarshHands.Reset();
}
void AWHLichRainFinale::ReleaseBeamCurses()
{
    for (const auto& Target : CursedByBeam)
        if (Target.IsValid()) UWHBansheeRainDebuffComponent::Leave(Target.Get(), this);
    CursedByBeam.Reset();
}

FVector AWHLichRainFinale::CounterPalm() const
{
    if (const auto* Mesh=CounterCaster->GetMesh())
        for (FName Socket : {FName(TEXT("hand_r")), FName(TEXT("Hand_R")), FName(TEXT("RightHand"))})
            if (Mesh->DoesSocketExist(Socket)) return Mesh->GetSocketLocation(Socket);
    return CounterCaster->GetActorLocation()+FVector::UpVector*25.f;
}

void AWHLichRainFinale::UpdateCounterBeam(const TArray<ACharacter*>& Players)
{
    if (bCounterWon) return;
    // Only a player standing in the beam lane can intercept it. Keep the same holder while eligible.
    auto CanPush=[&](ACharacter* P)
    {
        const FVector Pos=P->GetActorLocation();
        const FVector2D Flat(Pos), Start(FireOrigin.X,FireOrigin.Y), End(BeamEnd.X,BeamEnd.Y);
        const FVector2D Axis=End-Start;
        const double T=FVector2D::DotProduct(Flat-Start,Axis)/FMath::Max(1.,Axis.SizeSquared());
        if (T<0. || T>1.1 || (Flat-Start-T*Axis).Size()>BeamWidth+P->GetCapsuleComponent()->GetScaledCapsuleRadius()) return false;
        const FVector Input=P->GetCharacterMovement()->GetCurrentAcceleration().GetSafeNormal2D();
        return FVector::DotProduct(Input,(FireOrigin-Pos).GetSafeNormal2D())>.45;
    };
    ACharacter* P=Players.Contains(CounterCaster.Get()) && CanPush(CounterCaster) ? CounterCaster.Get() : nullptr;
    if (!P) for (auto* Candidate : Players) if (CanPush(Candidate)) { P=Candidate; break; }
    if (P!=CounterCaster) { CounterHold=0.f; CounterCaster=P; ForceNetUpdate(); }
    if (!P) return;
    CounterHold+=GetWorld()->GetDeltaSeconds();
    const float Alpha=FMath::Clamp(CounterHold/1.1f,0.f,1.f);
    ClashPoint=FMath::Lerp(CounterPalm(),FVector(FireOrigin),.22f+.76f*Alpha);
    if (Alpha>=1.f) { bCounterWon=true; ForceNetUpdate(); }
}

void AWHLichRainFinale::UpdateAuthority(float Age)
{
    auto* Boss=Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Boss || Boss->IsDead() || !Spell || (Spell->bHeavyStaggerActive && !bOwnStagger)) {Destroy();return;}
    auto* AI=Boss->FindComponentByClass<UWHLichCombatAI>();
    if (!AI || !AI->CombatArena) {Destroy();return;}
    TArray<ACharacter*> Players;
    for(auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
    {
        auto* P=It->Get()?Cast<ACharacter>(It->Get()->GetPawn()):nullptr;
        if(LivingPlayer(P) && AI->CombatArena->ContainsLocation(P->GetActorLocation())) Players.Add(P);
    }
    if(Players.IsEmpty()){Destroy();return;}
    if (Age<RainSeconds) UpdateStorm(Age,Players);
    if(!Players.Contains(Cast<ACharacter>(Aim.Get()))) Aim=Players[0];
    if(Beat<=ELichRainBeat::Aim)
    {
        const FVector ToTarget=Aim->GetActorLocation()-Boss->GetActorLocation();
        const float Error=FMath::FindDeltaAngleDegrees(WHLichFacing::Forward(*Boss).Rotation().Yaw,ToTarget.Rotation().Yaw);
        const float Step=FMath::Max(1.f,AI->FacingTurnRate)*GetWorld()->GetDeltaSeconds();
        Boss->AddActorWorldRotation(FRotator(0,FMath::Clamp(Error,-Step,Step),0));
    }
    if(Beat==ELichRainBeat::Rain && Age>=RainSeconds-Warn)
    {
        Beat=ELichRainBeat::Aim;
        if (!bLastStand) Spell->PlayCast(BeamCastAnimation ? BeamCastAnimation.Get() : Spell->CastAnimation.Get(),1.f);
        ForceNetUpdate();
    }
    if(Beat==ELichRainBeat::Aim)
    {
        FireOrigin=Palm();
        FVector Dir=(Aim->GetActorLocation()+FVector::UpVector*22.f-FireOrigin).GetSafeNormal();
        const FVector Far=FireOrigin+Dir*FMath::Max(2000.f,4.f*Extent.Size());
        FHitResult Wall;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(LichRainBeam),false,Boss);
        bool bHit = GetWorld()->LineTraceSingleByObjectType(Wall,FireOrigin,Far,FCollisionObjectQueryParams(ECC_WorldStatic),Q);
        // Some arena floors are movable meshes. Ignore triggers and actors that players can pass through.
        TArray<FHitResult> MovableSurfaces;
        GetWorld()->LineTraceMultiByObjectType(MovableSurfaces, FireOrigin, bHit ? Wall.ImpactPoint : Far,
            FCollisionObjectQueryParams(ECC_WorldDynamic), Q);
        for (const FHitResult& Hit : MovableSurfaces)
        {
            const auto* Surface = Hit.GetComponent();
            if (Surface && Hit.ImpactNormal.Z > .55f && !Cast<APawn>(Hit.GetActor()) &&
                Surface->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block && (!bHit || Hit.Distance < Wall.Distance))
            {
                Wall = Hit;
                bHit = true;
            }
        }
        BeamEnd = bHit ? Wall.ImpactPoint : Far;
        GroundHitNormal = bHit && Wall.ImpactNormal.Z > .55f ? Wall.ImpactNormal : FVector::ZeroVector;
        if(Age>=RainSeconds-BeamAimLockSeconds){Beat=ELichRainBeat::Locked;ForceNetUpdate();}
    }
    if(Beat==ELichRainBeat::Locked && Age>=RainSeconds)
    {
        ClearHands(); Beat=ELichRainBeat::Fire; FireOrigin=Palm(); ForceNetUpdate();
    }
    if(Beat==ELichRainBeat::Fire && Age<RainSeconds+Fire)
    {
        constexpr bool bEnableLastStandCounterBeam = false;
        if (bLastStand && bEnableLastStandCounterBeam) UpdateCounterBeam(Players);
        const FVector Path = (bLastStand && IsValid(CounterCaster) ? FVector(ClashPoint) : FVector(BeamEnd)) - FireOrigin;
        const FVector Front = FireOrigin + Path.GetSafeNormal() * BeamTravel(Age - RainSeconds, Path.Size(), bLastStand);
        TSet<TWeakObjectPtr<ACharacter>> StillInBeam;
        for(auto* P:Players)
        {
            if (bLastStand && P==CounterCaster) continue;
            const auto* Cap=P->GetCapsuleComponent();
            const FVector Axis=FVector::UpVector*(Cap->GetScaledCapsuleHalfHeight()-Cap->GetScaledCapsuleRadius());
            FVector A,B; FMath::SegmentDistToSegmentSafe(FireOrigin,Front,P->GetActorLocation()-Axis,P->GetActorLocation()+Axis,A,B);
            if(FVector::Dist(A,B)>BeamWidth+Cap->GetScaledCapsuleRadius()) continue;
            auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(P);
            if(!ASC || FWHCombatStatics::IsInvulnerable(ASC)||ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging")))) continue;
            if (CursedByBeam.Contains(P)) StillInBeam.Add(P);
            if (Age < NextBeamHit.FindRef(P)) continue;
            NextBeamHit.Add(P, Age + FMath::Max(.05f, Spell->FinaleHitInterval));
            if (!StillInBeam.Contains(P))
            {
                const auto& Rain = *Spell->Rain;
                const FIntVector Counts(Rain.OuterHandprintCount, Rain.MiddleHandprintCount, Rain.InnerHandprintCount);
                UWHBansheeRainDebuffComponent::Apply(P, this, Rain.MaxMoveSlowPercent, Rain.DamageTakenIncreasePercent,
                    Rain.DebuffLingerDuration, Rain.bBlockJump, Rain.VisionDarkness, 3, Counts, Rain.HandprintStyle);
                StillInBeam.Add(P);
            }
            FWHCombatStatics::ApplyRowDamage(Boss,Boss,ASC,Spell->FinaleDamageId);
        }
        for (const auto& Target : CursedByBeam)
            if (Target.IsValid() && !StillInBeam.Contains(Target))
                UWHBansheeRainDebuffComponent::Leave(Target.Get(), this);
        CursedByBeam = MoveTemp(StillInBeam);
    }
    if(Beat==ELichRainBeat::Fire && Age>=RainSeconds+Fire)
    {
        ReleaseBeamCurses();
        if (bLastStand && !bCounterWon) { Destroy(); return; }
        CounterCaster=nullptr;
        Beat=ELichRainBeat::Recover; bOwnStagger=true;
        LowerBy=FMath::Clamp(float(Boss->GetActorLocation().Z-GetActorLocation().Z)-Boss->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(),0.f,AI->PostVesselHoverHeight);
        Spell->SetHeavyStagger(true,GroggyTime); ForceNetUpdate();
    }
    if(Beat==ELichRainBeat::Recover)
    {
        float T=Age-RainSeconds-Fire;
        const float Desired=LowerBy*FMath::SmoothStep(0.f,.28f,T)*(1.f-FMath::SmoothStep(GroggyTime-.28f,GroggyTime,T));
        Boss->AddActorWorldOffset(FVector::UpVector*(Lowered-Desired),false);
        Lowered=Desired;
        if(T>=GroggyTime) Destroy();
    }
}
void AWHLichRainFinale::Render(float Age)
{
    RenderStorm(Age);
    const bool Wet=Beat<ELichRainBeat::Fire && Age<RainSeconds-1.f;
    if(Wet && !RainMID && Extent.GetMin()>0.f)
    {
        RainMID=Drops->CreateDynamicMaterialInstance(0);
        const int32 NX=FMath::Clamp(FMath::CeilToInt(Extent.X/380.f),1,36);
        const int32 NY=FMath::Clamp(FMath::CeilToInt(Extent.Y/210.f),1,48);
        FRandomStream R(973);
        for(int32 Y=0;Y<NY;++Y) for(int32 X=0;X<NX;++X)
        {
            FVector Pos((-1.f+2.f*(X+.5f)/NX)*Extent.X,(-1.f+2.f*(Y+.5f)/NY)*Extent.Y,260.f);
            Drops->AddInstance(FTransform(FRotator(0,R.FRandRange(-15.f,15.f),90),Pos,FVector(Extent.X*.02f/NX,5.2f,1.f)));
        }
    }
    Drops->SetVisibility(Wet);
    if(Wet && RainMID)
    {
        RainMID->SetScalarParameterValue(TEXT("EffectAge"),Age);
        RainMID->SetScalarParameterValue(TEXT("CycleDuration"),RainSeconds);
    }
    const bool Telegraph=Beat==ELichRainBeat::Aim || Beat==ELichRainBeat::Locked;
    const bool Firing = Beat == ELichRainBeat::Fire;

    if (Beat != HeardBeat)
    {
        const APawn* Listener = UGameplayStatics::GetPlayerPawn(this, 0);
        const FVector Local = Listener ? GetActorTransform().InverseTransformPosition(Listener->GetActorLocation()) : FVector::ZeroVector;
        if (Listener && FMath::Abs(Local.X) < Extent.X + 900.f && FMath::Abs(Local.Y) < Extent.Y + 900.f)
        {
            if ((Telegraph && HeardBeat == ELichRainBeat::Rain) || Firing)
            {
                TrackedAudio->Stop();
                BeamAudio->SetSound(Firing ? ReleaseSound.Get() : GatherSound.Get());
                const float ChargeOffset = FMath::Clamp(Age - (RainSeconds - Warn), 0.f, Warn);
                BeamAudio->SetVolumeMultiplier(Firing ? .92f : .82f);
                BeamAudio->Play(Firing ? 0.f : ChargeOffset);
                if (Firing)
                {
                    BeamFlowAudio->SetVolumeMultiplier(.68f);
                    BeamFlowAudio->FadeIn(.11f);
                }
            }
        }
        if (Beat == ELichRainBeat::Recover)
        {
            BeamAudio->FadeOut(.12f, 0.f);
            BeamFlowAudio->FadeOut(.12f, 0.f);
        }
        HeardBeat = Beat;
    }
    Line->SetVisibility(Telegraph);
    const bool bClashing=Firing && bLastStand && IsValid(CounterCaster);
    CounterBeam->SetVisibility(bClashing);
    ClashFlash->SetVisibility(bClashing);
    const FVector Start = Palm(), End = bClashing ? FVector(ClashPoint) : FVector(BeamEnd);
    if (bClashing)
    {
        const FVector Hand=CounterPalm(), Axis=End-Hand;
        CounterBeam->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Axis).ToQuat(),Hand+Axis*.5,
            FVector(.32f,.32f,Axis.Size()*.01f)));
        ClashFlash->SetWorldLocation(End);
        ClashFlash->SetWorldScale3D(FVector(.56f+.08f*FMath::Sin(Age*46.f)));
    }
    const FVector Direction = (End - Start).GetSafeNormal();
    const float Progress = FMath::Clamp((Age - RainSeconds + Warn) / Warn, 0.f, 1.f);
    const float ShotAge = FMath::Max(0.f, Age - RainSeconds);
    const float Distance = FVector::Distance(Start, End);
    if (Firing && !bClashing && !bGroundImpactPlayed && !GroundHitNormal.IsNearlyZero() &&
        Distance > 1.f && BeamTravel(ShotAge,Distance,bLastStand) >= Distance-.5f)
    {
        bGroundImpactPlayed = true;
        ContactStartAge = ShotAge;
        ContactMotes->SetWorldLocationAndRotation(End,FRotationMatrix::MakeFromZ(GroundHitNormal).ToQuat());
        for (const FName Emitter : {FName(TEXT("RibbonLeader001")), FName(TEXT("SparksFloat001")), FName(TEXT("SparksTailL")), FName(TEXT("Particle_Emitter001"))})
            ContactBurst->SetEmitterEnable(Emitter,false);
        const FVector GroundForward = FVector::VectorPlaneProject(Direction,GroundHitNormal).GetSafeNormal();
        constexpr float ImpactVisualScale = 1.45f;
        const FVector ContactCenter = End - GroundForward*12.f;
        ContactBurst->SetWorldScale3D(FVector(ImpactVisualScale));
        ContactBurst->SetWorldLocationAndRotation(ContactCenter+GroundHitNormal*(20.f * ImpactVisualScale), FRotationMatrix::MakeFromZ(GroundHitNormal).ToQuat());
        ContactVolume->SetWorldTransform(FTransform(FQuat::Identity,ContactCenter+GroundHitNormal*(28.f * ImpactVisualScale),FVector(2.8f * ImpactVisualScale)));
    }
    constexpr float ContactPulseInterval = .85f;
    if (Firing && !bClashing && bGroundImpactPlayed && ShotAge >= NextContactPulse)
    {
        NextContactPulse = ShotAge + ContactPulseInterval;
        ContactBurst->Activate(true);
        ContactBurst->AdvanceSimulation(3, 1.f/30.f);
    }
    if (bGroundImpactPlayed && Beat == ELichRainBeat::Recover && ContactBurst->IsActive())
    {
        if (ShotAge >= Fire + .8f) ContactBurst->DeactivateImmediate();
        else ContactBurst->Deactivate();
    }
    const float VolumeStrength = Firing ? 1.f : 1.f - FMath::SmoothStep(Fire, Fire+.22f, ShotAge);
    const bool bShowVolume = !bClashing && bGroundImpactPlayed && VolumeStrength > .001f;
    ContactMotes->SetVisibility(bShowVolume);
    if (bShowVolume) UpdateImpactMotes(*ContactMotes,ShotAge-ContactStartAge,VolumeStrength);
    ContactVolume->SetVisibility(bShowVolume);
    if (bShowVolume)
    {
        ContactVolume->SetScalarParameterValueOnMaterials(TEXT("Strength"),VolumeStrength);
        ContactVolume->SetScalarParameterValueOnMaterials(TEXT("PulseAge"),FMath::Max(0.f, ShotAge - NextContactPulse + ContactPulseInterval));
    }
    const float Radius = FMath::Lerp(5.f, 47.f, Progress) +
        (Firing ? 2.f * FMath::Exp(-ShotAge * 12.f) : 0.f);
    const bool bShell = Telegraph || (Firing && ShotAge < ShellLifetime);
    Charge->SetVisibility(bShell);
    const float AxialRadius = Radius * .91f;
    const FVector ChargeCenter = Start + Direction * (AxialRadius + 1.f);
    if (bShell)
    {
        Charge->SetWorldLocationAndRotation(ChargeCenter, FRotationMatrix::MakeFromZ(Direction).ToQuat());
        Charge->SetScalarParameterValueOnMaterials(TEXT("BeamFiring"), Firing ? FMath::Clamp(ShotAge / ShellLifetime, .001f, 1.f) : 0.f);
        Charge->SetWorldScale3D(FVector(Radius, Radius, AxialRadius) * .02f);
        Charge->SetScalarParameterValueOnMaterials(TEXT("Ignition"),
            Firing ? FMath::Exp(-ShotAge * 14.f) : 0.f);
    }
    if (Telegraph)
    {
        const FVector Flat(End.X-Start.X,End.Y-Start.Y,0);
        FVector Mid=Start+Flat*.5f;Mid.Z=GetActorLocation().Z+3;
        Line->SetWorldTransform(FTransform(Flat.Rotation(),Mid,FVector(Flat.Size()*.01f,BeamWidth*.02f,1)));
    }
    constexpr float BurstDuration = .27f;
    const bool bBurst = Firing && ShotAge < BurstDuration;
    MuzzleBurst->SetVisibility(bBurst);
    Core->SetVisibility(Firing);
    JetMouth->SetVisibility(Firing);
    if(Firing)
    {
        const FVector Outlet = Start + Direction * 2.f;
        const FVector Opening = ChargeCenter + Direction * (AxialRadius * .72f);
        if (bBurst)
        {
            const float T = ShotAge / BurstDuration;
            const float Expansion = 1.f - FMath::Square(1.f - T);
            MuzzleBurst->SetWorldLocationAndRotation(Opening + Direction * (24.f * Expansion),
                FRotationMatrix::MakeFromZ(Direction).ToQuat());
            MuzzleBurst->SetWorldScale3D(FVector(.20f + Expansion * .94f, .20f + Expansion * .94f, .16f + Expansion * .54f));
            MuzzleBurst->SetScalarParameterValueOnMaterials(TEXT("Rupture"), 1.f - T);
        }
        if (!BeamMID)
        {
            BeamMID = Core->CreateDynamicMaterialInstance(0);
            if (BeamMID)
            {
                BeamMID->SetScalarParameterValue(TEXT("Shaft"), 1.f);
                JetMouth->SetMaterial(0, BeamMID);
            }
        }
        if (BeamMID)
        {
            BeamMID->SetVectorParameterValue(TEXT("PalmWorld"), FLinearColor(Outlet));
            BeamMID->SetVectorParameterValue(TEXT("GroundContactPoint"), FLinearColor(End));
            BeamMID->SetVectorParameterValue(TEXT("GroundContactAxis"),
                FLinearColor(GroundHitNormal.IsNearlyZero() ? FVector::ZeroVector : Direction));
        }
        const float Open = FMath::SmoothStep(0.f, .12f, ShotAge);
        const float Pressure = .33f + .67f * Open + .10f * Open * FMath::Sin(ShotAge * 38.f);
        // A round shaft intersects a sloped surface in an ellipse. Bury its far rim so
        // the opaque floor clips every part of the shaft before the cylinder end cap.
        const double Incidence = -FVector::DotProduct(Direction, GroundHitNormal);
        double VisualDistance = Distance;
        if (!bClashing && Incidence > UE_SMALL_NUMBER)
        {
            const double RimHeight = StreamRadius * Pressure * FMath::Sqrt(FMath::Max(0.,1.-Incidence*Incidence));
            VisualDistance += (RimHeight + 2.) / Incidence;
        }
        const float Length = FMath::Max(0.f, BeamTravel(ShotAge,VisualDistance,bLastStand) - 2.f);
        const FQuat Orientation = FRotationMatrix::MakeFromZ(Direction).ToQuat();
        if (!JetMouth->GetNumSections())
        {
            BuildJetMouth(*JetMouth);
            BuildTornRim(*JetMouth);
            JetMouth->CreateDynamicMaterialInstance(1, BeamMID ? BeamMID->Parent.Get() : Core->GetMaterial(0));
        }
        // Let the rim unfurl with the rupture and stay open for the rest of the shot.
        const float Rim = FMath::SmoothStep(.035f,.15f,ShotAge);
        JetMouth->SetMeshSectionVisible(1,Rim > .001f);
        if (auto* RimMID = Cast<UMaterialInstanceDynamic>(JetMouth->GetMaterial(1)))
            RimMID->SetScalarParameterValue(TEXT("TornRim"), Rim);
        JetMouth->SetWorldTransform(FTransform(Orientation, Outlet,
            FVector(Pressure, Pressure, FMath::Min(1.f, Length / MouthLength))));
        const float BodyLength = FMath::Max(0.f, Length - MouthLength);
        Core->SetVisibility(BodyLength > 1.f);
        const float Rad = StreamRadius * Pressure * .02f;
        Core->SetWorldTransform(FTransform(Orientation, Outlet + Direction * (MouthLength + BodyLength * .5f),
            FVector(Rad, Rad, BodyLength * .01f)));
        Beam->SetWorldLocationAndRotation(Opening,Direction.Rotation());
        Beam->SetWorldScale3D(FVector(.75f));
        Beam->SetVariableLinearColor(TEXT("Color"),FLinearColor(.42f,.13f,1.2f));

        if(!bPlayedBeam){Beam->Activate(true);bPlayedBeam=true;}
    }
    else if(bPlayedBeam){Beam->DeactivateImmediate();bPlayedBeam=false;}
}
void AWHLichRainFinale::UpdatePalmPose(float Age)
{
    if (!bLastStand || !PalmReach || !GetOwner()) return;
    if (Beat == ELichRainBeat::Recover) { ReturnFromPalmPose(); return; }
    const float Elapsed = Age - RainSeconds + PalmReach->GetPlayLength();
    if (bReached || Elapsed < 0.f) return;
    auto* AI = GetOwner()->FindComponentByClass<UWHLichCombatAI>();
    auto* Mesh = AI ? AI->GetReaperVisual() : nullptr;
    if (!Mesh) return;
    Mesh->PlayAnimation(PalmReach, false);
    Mesh->SetPosition(FMath::Min(Elapsed, PalmReach->GetPlayLength()), false);
    bReached = true;
}

void AWHLichRainFinale::ReturnFromPalmPose()
{
    if (!bReached) return;
    bReached = false;
    auto* Boss = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!IsValid(Boss) || Boss->IsDead()) return;
    auto* AI = Boss->FindComponentByClass<UWHLichCombatAI>();
    auto* Mesh = AI ? AI->GetReaperVisual() : nullptr;
    if (!Mesh || !Mesh->GetSingleNodeInstance() || Mesh->GetSingleNodeInstance()->GetCurrentAsset() != PalmReach || !PalmReturn) return;
    Mesh->PlayAnimation(PalmReturn, false);
    TWeakObjectPtr<UAnimSequence> ReturnClip = PalmReturn.Get();
    FTimerHandle Timer;
    GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(Mesh, [Mesh, AIRef=TWeakObjectPtr<UWHLichCombatAI>(AI), ReturnClip]()
    {
        if (AIRef.IsValid() && Mesh->GetSingleNodeInstance() && Mesh->GetSingleNodeInstance()->GetCurrentAsset() == ReturnClip.Get())
            Mesh->PlayAnimation(AIRef->GetReaperIdle(), true);
    }), PalmReturn->GetPlayLength(), false);
}

void AWHLichRainFinale::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const auto* GS=GetWorld()->GetGameState();
    if(StartTime<0 || !GS) return;
    const float Age=GS->GetServerWorldTimeSeconds()-StartTime;
    UpdatePalmPose(Age);
    if(HasAuthority()) UpdateAuthority(Age);
    if(!IsActorBeingDestroyed() && GetNetMode()!=NM_DedicatedServer) Render(Age);
}
void AWHLichRainFinale::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Reason == EEndPlayReason::Destroyed) ReturnFromPalmPose();
    BeamFlowAudio->Stop();
    BeamAudio->Stop();
    if (HasAuthority()) ReleaseBeamCurses();
    if(HasAuthority() && Spell)
    {
        ClearHands();
        if(auto* Boss=Cast<AWHMonsterCharacterBase>(GetOwner()); Boss && !Boss->IsDead())
        {
            if(Lowered>0) Boss->AddActorWorldOffset(FVector::UpVector*Lowered);
            if(bOwnStagger) Spell->SetHeavyStagger(false,0.f);
            else if(!Spell->bHeavyStaggerActive) Spell->FinishCast();
        }
        Spell->Casting=false;Spell->Aim.Reset();Spell->Finale=nullptr;
        Spell->NextSearch=GetWorld()->GetTimeSeconds()+Spell->Cooldown;
    }
    Super::EndPlay(Reason);
}
void AWHLichRainFinale::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHLichRainFinale,bLastStand);
    DOREPLIFETIME(AWHLichRainFinale,CounterCaster);
    DOREPLIFETIME(AWHLichRainFinale,ClashPoint);
    DOREPLIFETIME(AWHLichRainFinale,Extent);
    DOREPLIFETIME(AWHLichRainFinale,StartTime);
    DOREPLIFETIME(AWHLichRainFinale,RainSeconds);
    DOREPLIFETIME(AWHLichRainFinale,Beat);
    DOREPLIFETIME(AWHLichRainFinale,StormSeed);
    DOREPLIFETIME(AWHLichRainFinale,StormVolley);
    DOREPLIFETIME(AWHLichRainFinale,StormStrikeTime);
    DOREPLIFETIME(AWHLichRainFinale,StormTracked);
    DOREPLIFETIME(AWHLichRainFinale,StormTarget);
    DOREPLIFETIME(AWHLichRainFinale,StormSites);
    DOREPLIFETIME(AWHLichRainFinale,SkySiteIndices);
    DOREPLIFETIME(AWHLichRainFinale,GroundHitNormal);
    DOREPLIFETIME(AWHLichRainFinale,BeamEnd);
    DOREPLIFETIME(AWHLichRainFinale,FireOrigin);
}
