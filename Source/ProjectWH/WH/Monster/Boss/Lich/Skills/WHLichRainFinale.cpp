#include "WHLichRainFinale.h"
#include "WH/Monster/Audio/WHMonsterAudioComponent.h"
#include "WHLichCastingSeal.h"
#include "Engine/OverlapResult.h"
#include "Engine/LocalPlayer.h"
#include "Camera/PlayerCameraManager.h"
#include "WHLichBeamDuel.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "TimerManager.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/AudioComponent.h"
#include "WH/Audio/WHMusicSubsystem.h"
#include "WH/Audio/WHAudioSettings.h"
#include "WH/Audio/WHAnimNotify_Footstep.h"
#include "Sound/SoundWave.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundConcurrency.h"
#include "WHLichOrb.h"
#include "WH/Monster/Boss/Lich/Movement/WHLichFacing.h"
#include "WH/Monster/Boss/Lich/AI/WHLichCombatAI.h"
#include "WH/Monster/Boss/Shared/WHChampionArena.h"
#include "WH/Monster/Boss/Shared/WHChampionPushComponent.h"
#include "WH/PCG/WHRoomSpotComponent.h"
#include "WH/Monster/Banshee/WHBansheeCursedRain.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/Monster/Banshee/WHBansheeRainDebuff.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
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
constexpr float LastStandBeamScale = 2.5f;
constexpr float LastStandExtraHeight = 245.f;
constexpr float CounterWaveTime=.36f;
constexpr float ShellLifetime = .23f;

// A reusable section gives the jet a narrow throat and a shoulder that swells under pressure.
void BuildJetMouth(UProceduralMeshComponent& Mesh)
{
    constexpr int32 Rings = 32, Sides = 32;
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
// Continue the sidewall UVs over a short inward bevel; the beam core fills its opening.
float BeamTipProfile(float Along)
{
    const float T=FMath::Clamp((Along-.50f)*2.f,0.f,1.f);
    const float Ease=T*T*T*(T*(T*6.f-15.f)+10.f);
    return 1.f-.045f*Ease;
}

void BuildContactBevel(UProceduralMeshComponent& Mesh)
{
    constexpr int32 Sides=48;
    constexpr float Radii[]={1.f,.985f,.935f,.80f};
    constexpr float Depths[]={0.f,.45f,.80f,1.f};
    TArray<FVector> Positions,Normals;
    TArray<FVector2D> UVs;
    TArray<int32> Indices;
    for (int32 Ring=0; Ring<UE_ARRAY_COUNT(Radii); ++Ring)
    {
        for (int32 J=0; J<=Sides; ++J)
        {
            const float U=float(J)/Sides;
            const FVector Radial(FMath::Cos(2.f*PI*U),FMath::Sin(2.f*PI*U),0);
            Positions.Add(Radial*Radii[Ring]+FVector::UpVector*Depths[Ring]);
            Normals.Add((Radial+FVector::UpVector*.22f*Depths[Ring]).GetSafeNormal());
            UVs.Emplace(U,1.f+.035f*Depths[Ring]);
            if (Ring>0 && J<Sides)
            {
                const int32 B=Ring*(Sides+1)+J,A=B-Sides-1;
                Indices.Append({A,B,A+1,A+1,B,B+1});
            }
        }
    }
    Mesh.CreateMeshSection_LinearColor(0,Positions,Indices,Normals,UVs,{},{},false);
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
    if (bLastStand) return Distance * FMath::SmoothStep(0.f, AWHLichRainFinale::BeamArrival, Age);
    return FMath::Clamp(Age * 3800.f + Distance * FMath::SmoothStep(.12f, .40f, Age), 0.f, Distance);
}
// Arena walls may be movable, instanced, or part of a room actor.
bool TraceBeamCover(const AActor& SpellActor, const FVector& Start, const FVector& End, FHitResult& Nearest)
{
    FCollisionObjectQueryParams Objects(ECC_WorldStatic);
    Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(LichBeamCover), false, &SpellActor);
    Query.AddIgnoredActor(SpellActor.GetOwner());
    TArray<FHitResult> Hits;
    SpellActor.GetWorld()->LineTraceMultiByObjectType(Hits, Start, End, Objects, Query);
    bool bFound = false;
    for (const FHitResult& Hit : Hits)
    {
        const auto* Surface = Hit.GetComponent();
        if (!Surface || Cast<APawn>(Hit.GetActor()) || Surface->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block) continue;
        if (!bFound || Hit.Distance < Nearest.Distance)
        {
            Nearest = Hit;
            bFound = true;
        }
    }
    return bFound;
}
// Parallel to the shot, with flat end caps so a wall behind the player is irrelevant.
bool HasDuelClearance(const AActor& Spell, const FVector& Start, const FVector& End)
{
    const FVector Path = End - Start;
    const double Length = Path.Size();
    if (Length < 1.) return false;
    const FMatrix Basis = FRotationMatrix::MakeFromX(Path / Length);
    const FVector Up = Basis.GetUnitAxis(EAxis::Z);
    const FVector Middle = (Start + End) * .5;
    const FQuat Orientation = Basis.ToQuat();
    FCollisionObjectQueryParams Objects(ECC_WorldStatic);
    Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(LichDuelClearance), false, &Spell);
    Query.AddIgnoredActor(Spell.GetOwner());

    // Stacked strips bound the circular cross section, including the space between rays.
    constexpr int32 Strips = 8;
    constexpr float Radius = StreamRadius * LastStandBeamScale;
    constexpr float HalfHeight = Radius / Strips;
    TArray<FOverlapResult> Hits;
    for (int32 Index = 0; Index < Strips; ++Index)
    {
        const float Height = (2 * Index + 1) * HalfHeight - Radius;
        const float Inner = FMath::Max(0.f, FMath::Abs(Height) - HalfHeight);
        const float HalfWidth = FMath::Sqrt(Radius * Radius - Inner * Inner);
        Hits.Reset();
        Spell.GetWorld()->OverlapMultiByObjectType(Hits, Middle + Up * Height, Orientation, Objects,
            FCollisionShape::MakeBox(FVector(Length * .5, HalfWidth, HalfHeight)), Query);
        for (const FOverlapResult& Hit : Hits)
        {
            const auto* Surface = Hit.GetComponent();
            if (Surface && !Cast<APawn>(Hit.GetActor()) && Surface->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block)
            {
                // The lower rim may graze low floor tiles while the player stands on them.
                const double FloorLimit = FMath::Min(Start.Z, End.Z) - Radius * .5;
                if (Height < 0.f && Surface->Bounds.Origin.Z + Surface->Bounds.BoxExtent.Z < FloorLimit)
                    continue;
                UE_LOG(LogTemp, VeryVerbose, TEXT("Duel clearance blocked by %s.%s from %s to %s"), *GetNameSafe(Hit.GetActor()), *GetNameSafe(Surface), *Start.ToString(), *End.ToString());
                return false;
            }
        }
    }
    return true;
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
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Raise(TEXT("/Game/WH/Monster/BP/Anima/Lich/Duel/A_DuelRanged01Raise"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Brace(TEXT("/Game/WH/Monster/BP/Anima/Lich/Duel/A_DuelRanged01Hold"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Push(TEXT("/Game/WH/Monster/BP/Anima/Lich/Duel/A_DuelRanged01ThreeSteps"));
    static ConstructorHelpers::FObjectFinder<USoundWave> GruntA(TEXT("/Game/WH/Monster/Audio/Lich/DuelPlayer/SW_DuelPlayerEffortA"));
    static ConstructorHelpers::FObjectFinder<USoundWave> GruntB(TEXT("/Game/WH/Monster/Audio/Lich/DuelPlayer/SW_DuelPlayerEffortB"));
    static ConstructorHelpers::FObjectFinder<USoundWave> Resolve(TEXT("/Game/WH/Monster/Audio/Lich/DuelPlayer/SW_DuelPlayerResolve"));
    EffortA=GruntA.Object;
    EffortB=GruntB.Object;
    ResolveVoice=Resolve.Object;
    DuelRaise=Raise.Object; DuelBrace=Brace.Object; DuelPush=Push.Object;
    static ConstructorHelpers::FObjectFinder<UAnimSequence> DefeatFallAnim(TEXT("/Game/WH/Characters/Heroes/BattleMage/VRM/Animations/Hurt/A_WHBattleMage_Hurt_Heavy_VRM"));
    DefeatFall=DefeatFallAnim.Object;
    static ConstructorHelpers::FObjectFinder<UAnimSequence> DefeatGetUpAnim(TEXT("/Game/WH/Characters/Heroes/BattleMage/VRM/Animations/Hurt/A_WHBattleMage_Hurt_GetUp_VRM"));
    DefeatGetUp=DefeatGetUpAnim.Object;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    static ConstructorHelpers::FObjectFinder<USoundWave> Choir(TEXT("/Game/WH/Monster/Audio/Lich/Music/SW_Lich_EpicDuelChoir"));
    MusicChoir = Choir.Object;
    static ConstructorHelpers::FObjectFinder<USoundWave> BeamGather(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_LichBeamCharge"));
    static ConstructorHelpers::FObjectFinder<USoundWave> BeamRelease(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_LichBeamBlast"));
    BeamAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("RainFinaleAudio"));
    static ConstructorHelpers::FObjectFinder<USoundWave> BeamFlow(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_LichBeamFlow"));
    BeamFlowAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("BeamSustainAudio"));
    BeamFlowAudio->SetSound(BeamFlow.Object);
    for (auto* Audio : {BeamAudio.Get(), BeamFlowAudio.Get()})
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
    static ConstructorHelpers::FObjectFinder<USoundWave> Roll(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_LichThunderRoll"));
    static ConstructorHelpers::FObjectFinder<USoundWave> Roll01(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_LichThunderRoll01"));
    static ConstructorHelpers::FObjectFinder<USoundWave> Roll03(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_LichThunderRoll03"));
    static ConstructorHelpers::FObjectFinder<USoundWave> Roll04(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_LichThunderRoll04"));
    LastStandThunderRolls = {Roll01.Object, Roll.Object, Roll03.Object, Roll04.Object};
    static ConstructorHelpers::FObjectFinder<USoundWave> Fall(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_LichSkyColumnFall"));
    static ConstructorHelpers::FObjectFinder<USoundWave> Hit(TEXT("/Game/WH/Monster/Audio/Lich/BlackRain/S_LichSkyColumnHit"));
    SkyFallSound = Fall.Object;
    SkyHitSound = Hit.Object;
    SkyFallConcurrency = CreateDefaultSubobject<USoundConcurrency>(TEXT("ColumnDescentVoices"));
    SkyHitConcurrency = CreateDefaultSubobject<USoundConcurrency>(TEXT("ColumnImpactVoices"));
    StrikeConcurrency = CreateDefaultSubobject<USoundConcurrency>(TEXT("LastStandThunderVoices"));
    for (auto* Group : {SkyFallConcurrency.Get(), SkyHitConcurrency.Get(), StrikeConcurrency.Get()})
    {
        Group->Concurrency.MaxCount = Group == StrikeConcurrency.Get() ? 4 : 2;
        Group->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopFarthestThenOldest;
        Group->Concurrency.VoiceStealReleaseTime = Group == StrikeConcurrency.Get() ? .18f : .035f;
    }
    SkyThunderSounds = {Sky1.Object, Sky2.Object};
    ThunderSounds = {Thunder1.Object, Thunder2.Object, Thunder3.Object, Thunder4.Object, Thunder5.Object};
    ThunderAttenuation = CreateDefaultSubobject<USoundAttenuation>(TEXT("ThunderDistance"));
    ThunderAttenuation->Attenuation.AttenuationShapeExtents = FVector(210.f);
    ThunderAttenuation->Attenuation.FalloffDistance = 3300.f;
    BarrageAttenuation = CreateDefaultSubobject<USoundAttenuation>(TEXT("BarrageDistance"));
    BarrageAttenuation->Attenuation.AttenuationShapeExtents = FVector(1800.f);
    BarrageAttenuation->Attenuation.FalloffDistance = 6500.f;
    ThunderConcurrency = CreateDefaultSubobject<USoundConcurrency>(TEXT("ThunderVoices"));
    ThunderConcurrency->Concurrency.MaxCount = 2;
    ThunderConcurrency->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopOldest;
    ThunderConcurrency->Concurrency.VoiceStealReleaseTime = .22f;
    static ConstructorHelpers::FObjectFinder<USoundWave> ImpactSound(TEXT("/Game/WH/Monster/Audio/Lich/SW_LichFlickTuwung0791"));
    CounterImpact = ImpactSound.Object;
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
    ChargeSpiral=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ScytheChargeSpiral"));
    for (auto* Part : {StormInk.Get(),StormWarnings.Get(),StormArcs.Get(),SkySeals.Get(),SkyBeams.Get(),SkyRipples.Get(),SkyElectricity.Get(),CloudFlashes.Get(),ChargeSpiral.Get()})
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
    CastingSeals = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("BeamCastingSeals"));
    CastingSeals->SetupAttachment(RootComponent);
    CastingSeals->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CastingSeals->SetGenerateOverlapEvents(false);
    CastingSeals->SetCanEverAffectNavigation(false);
    CastingSeals->SetCastShadow(false);
    for (int32 Layer = 0; Layer < 3; ++Layer) CastingSeals->SetMaterial(Layer, Seal.Object);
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
    ChargeSpiral->SetStaticMesh(Shaft.Object);
    ChargeSpiral->SetNumCustomDataFloats(1);
    ChargeSpiral->SetMaterial(0,Arc.Object);
    SkyElectricity->SetTranslucentSortPriority(3);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Light(TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial"));
    VictoryMotes=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("VictoryDissolveMotes"));
    VictoryMotes->SetupAttachment(RootComponent);
    VictoryMotes->SetNumCustomDataFloats(1);
    VictoryMotes->SetStaticMesh(Sphere.Object);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> GoldMote(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_VictoryGoldMote"));
    VictoryMotes->SetMaterial(0,GoldMote.Object);
    VictoryMotes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    VictoryMotes->SetCanEverAffectNavigation(false);
    VictoryMotes->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Remnant(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_VictoryRemnant"));
    VictoryRemnantMaterial=Remnant.Object;
    CounterBeam=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlayerCounterBeam"));
    ClashFlash=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BeamClashPoint"));
    static ConstructorHelpers::FObjectFinder<UNiagaraSystem> PlayerFire(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/ParryFire/Player/Niagara/Fire/NS_Hit_Parrying_Fire_"));
    static ConstructorHelpers::FObjectFinder<UNiagaraSystem> LichFire(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/ParryFire/Lich/Niagara/Fire/NS_Hit_Parrying_Fire_"));
    for (const FName Name : {FName(TEXT("DuelContactBurst")),FName(TEXT("DuelContactBurstB")),FName(TEXT("DuelContactBurstC"))})
    {
        for (bool bPlayer : {true,false})
        {
            const FName ComponentName=bPlayer ? Name : FName(*(Name.ToString()+TEXT("Lich")));
            auto* Burst=CreateDefaultSubobject<UNiagaraComponent>(ComponentName);
            Burst->SetupAttachment(RootComponent);
            Burst->SetAutoActivate(false);
            Burst->SetAsset(bPlayer ? PlayerFire.Object : LichFire.Object);
            Burst->SetTranslucentSortPriority(bPlayer ? 2 : 3);
            ClashImpacts.Add(Burst);
        }
    }
    DenseBeam=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DenseBeamInterior"));
    ClashRings=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ClashPressureRings"));
    ClashSparks=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ClashDischarge"));
    ClashWind = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("BeamClashWind"));
    ClashWind->SetupAttachment(RootComponent);
    ClashWind->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ClashWind->SetGenerateOverlapEvents(false);
    ClashWind->SetCanEverAffectNavigation(false);
    ClashWind->SetCastShadow(false);
    ClashWind->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> WindInk(TEXT("/Game/WH/Monster/VFX/Lich/M_LichOrbWind"));
    ClashWind->SetMaterial(0, WindInk.Object);
    ClashRings->SetStaticMesh(Plane.Object);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Shockfront(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_DuelContactShockfront"));
    ClashRings->SetMaterial(0,Shockfront.Object);
    ClashRings->SetNumCustomDataFloats(1);
    ClashRings->SetTranslucentSortPriority(4);
    ClashSparks->SetStaticMesh(Sphere.Object);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Ember(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_DuelHotEmber"));
    ClashSparks->SetMaterial(0,Ember.Object);
    ClashSparks->SetTranslucentSortPriority(6);

    DenseBeam->SetStaticMesh(Shaft.Object);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Solid(TEXT("/Engine/BasicShapes/BasicShapeMaterial"));
    DenseBeam->SetMaterial(0,Solid.Object);
    for (UStaticMeshComponent* Part : TArray<UStaticMeshComponent*>{CounterBeam.Get(),ClashFlash.Get(),DenseBeam.Get(),ClashRings.Get(),ClashSparks.Get()})
    {
        Part->SetupAttachment(RootComponent);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
        Part->SetVisibility(false);
    }
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> StreamMaterial(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_DuelCounterStream"));
    CounterSheath=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("DuelCounterSheath"));
    CounterSheath->SetupAttachment(RootComponent);
    CounterSheath->SetMaterial(0,StreamMaterial.Object);
    CounterSheath->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CounterSheath->SetCanEverAffectNavigation(false);
    CounterSheath->SetCastShadow(false);
    CounterSheath->SetVisibility(false);
    PalmPulse=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DuelPalmPulse"));
    PalmPulse->SetupAttachment(RootComponent);
    PalmPulse->SetStaticMesh(Sphere.Object);
    PalmPulse->SetMaterial(0,Light.Object);
    PalmPulse->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    PalmPulse->SetCanEverAffectNavigation(false);
    PalmPulse->SetCastShadow(false);
    PalmPulse->SetVisibility(false);
    PlayerContactCap=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("PlayerPressureFront"));
    LichContactCap=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("LichPressureFront"));
    for (auto* Cap : {PlayerContactCap.Get(), LichContactCap.Get()})
    {
        Cap->SetupAttachment(RootComponent);
        Cap->SetMaterial(0,Solid.Object);
        Cap->SetVisibility(false);
        Cap->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Cap->SetCanEverAffectNavigation(false);
        Cap->SetCastShadow(false);
    }
    PlayerContactCap->SetMaterial(0,StreamMaterial.Object);
    CounterBeam->SetStaticMesh(Shaft.Object);
    ClashFlash->SetStaticMesh(Sphere.Object);
    CounterBeam->SetMaterial(0,Light.Object);
    ClashFlash->SetMaterial(0,Solid.Object);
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
    FailedShotSmoke = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FailedShotSmoke"));
    FailedShotSmoke->SetupAttachment(RootComponent);
    FailedShotSmoke->SetStaticMesh(Sphere.Object);
    FailedShotSmoke->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FailedShotSmoke->SetCanEverAffectNavigation(false);
    FailedShotSmoke->SetCastShadow(false);
    FailedShotSmoke->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> FailedSmokeMaterial(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_LichFailedBeamSmoke"));
    FailedShotSmoke->SetMaterial(0, FailedSmokeMaterial.Object);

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
    if (bLastStand)
    {
        PushTowardEntrance(*Box, AI->CombatArena->GetParentActor());
        StartTime += 1.2;
        bOpeningBlinkPending = true;
        ForceNetUpdate();
        return true;
    }
    return SpawnMarshHands();
}

void AWHLichRainFinale::PushTowardEntrance(const UBoxComponent& Bounds, const AActor* Room)
{
    const FTransform Frame = Bounds.GetComponentTransform();
    const FVector Size = Bounds.GetScaledBoxExtent();
    FVector Toward = Room ? -Room->GetActorForwardVector() : -Bounds.GetForwardVector();
    if (Room)
    {
        const auto Spots = UWHRoomSpotComponent::FindSpots(Room, EWHRoomSpotType::PlayerSpot);
        if (!Spots.IsEmpty())
        {
            const FVector Delta = Spots[0]->GetComponentLocation() - Bounds.GetComponentLocation();
            if (Delta.SizeSquared2D() > FMath::Square(100.f)) Toward = Delta;
        }
    }
    const FVector Local = Frame.InverseTransformVectorNoScale(Toward);
    const int32 Axis = FMath::Abs(Local.X) >= FMath::Abs(Local.Y) ? 0 : 1;
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        ACharacter* Player = It->Get() ? It->Get()->GetCharacter() : nullptr;
        if (!LivingPlayer(Player)) continue;
        FVector Point = Frame.InverseTransformPositionNoScale(Player->GetActorLocation());
        if (FMath::Abs(Point.X)>Size.X || FMath::Abs(Point.Y)>Size.Y || FMath::Abs(Point.Z)>Size.Z) continue;
        // Keep the capsule inside the encounter volume through the push's braking step.
        const float Margin = Player->GetCapsuleComponent()->GetScaledCapsuleRadius() + 215.f;
        Point[Axis] = FMath::Sign(Local[Axis])*FMath::Max(0., Size[Axis]-Margin);
        const int32 Lateral = 1-Axis;
        const float EntranceLane = FMath::Clamp(Local[Lateral], -Size[Lateral]+Margin, Size[Lateral]-Margin);
        Point[Lateral] = FMath::Lerp(EntranceLane, Point[Lateral], .45);
        UWHChampionPushComponent::PushToLocation(Player, Frame.TransformPositionNoScale(Point), .85f);
    }
}

bool AWHLichRainFinale::SpawnMarshHands()
{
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
        if (const auto* AI=C->FindComponentByClass<UWHLichCombatAI>(); AI && AI->IsTransformedReaper())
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
    {
        if (Mesh->DoesSocketExist(TEXT("IndexProximal_L")) && Mesh->DoesSocketExist(TEXT("LittleProximal_L")) && Mesh->DoesSocketExist(TEXT("Hand_L")))
        {
            const FVector Wrist=Mesh->GetSocketLocation(TEXT("Hand_L"));
            const FVector Index=Mesh->GetSocketLocation(TEXT("IndexProximal_L"));
            const FVector Little=Mesh->GetSocketLocation(TEXT("LittleProximal_L"));
            return FMath::Lerp(Wrist,(Index+Little)*.5f,.65f) + FVector::CrossProduct(Index-Wrist,Little-Wrist).GetSafeNormal()*1.5f;
        }
        for (FName Socket : {FName(TEXT("hand_l")), FName(TEXT("Hand_L")), FName(TEXT("LeftHand"))})
            if (Mesh->DoesSocketExist(Socket)) return Mesh->GetSocketLocation(Socket);
    }
    return CounterCaster->GetActorLocation()+FVector::UpVector*25.f;
}

bool AWHLichRainFinale::StormActive(float Age) const
{
    if (Beat == ELichRainBeat::WaitingForTarget) return true;
    return Age < StormEndTime() && (Beat < ELichRainBeat::Fire || (bLastStand && Beat == ELichRainBeat::Fire));
}

float AWHLichRainFinale::DuelShotAge() const
{
    const auto* GS=GetWorld()->GetGameState();
    return GS ? GS->GetServerWorldTimeSeconds()-StartTime-RainSeconds : -1.f;
}

bool AWHLichRainFinale::AcceptsDuelInput(const AWHLichBeamDuel* Sender, const APawn* Player) const
{
    return Sender && Sender == Duel && Player && Player == CounterCaster && Beat == ELichRainBeat::Fire &&
        DuelShotAge() >= BraceEnd && !bCounterWon && GetWorld()->GetGameState()->GetServerWorldTimeSeconds() < StartTime + RainSeconds + DuelWindow;
}

void AWHLichRainFinale::CommitCounterVictory(const AWHLichBeamDuel* Sender)
{
    if (HasAuthority() && Sender && Sender == Duel && Sender->Taps == AWHLichBeamDuel::Required)
        bVictoryCommitted = true;
}

void AWHLichRainFinale::ResolveCounterVictory()
{
    if (!bVictoryCommitted) return;
    bVictoryCommitted = false;
    auto* Boss = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (IsValid(Boss) && !Boss->IsDead())
        if (auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Boss))
        {
            if (auto* AI = Boss->FindComponentByClass<UWHLichCombatAI>()) AI->AllowFinalDefeat();
            ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(), 0.f);
        }
}

void AWHLichRainFinale::WaitForDuelTarget(float Age)
{
    EndDuel();
    ReleaseBeamCurses();
    NextBeamHit.Reset();
    LastFootTravel = 0.f;
    ClashTaps = 0;
    TapPressureOffset = 0.f;
    LastPressureAge = StepShotAge = SecondStepAge = ThirdStepAge = -1.f;
    Beat = ELichRainBeat::WaitingForTarget;
    NextSightCheck = Age + 1.f;
    ForceNetUpdate();
}

void AWHLichRainFinale::BeginDuel(ACharacter* Player)
{
    auto* PC = Player ? Cast<APlayerController>(Player->GetController()) : nullptr;
    auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Player);
    if (!PC || !ASC) return;
    // A lingering defeat camera must restore its lock before a new duel takes the player.
    if (DefeatedDuel.IsValid()) DefeatedDuel->Destroy();
    DefeatedDuel.Reset();
    FActorSpawnParameters Params;
    Params.Owner = PC;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Duel = GetWorld()->SpawnActor<AWHLichBeamDuel>(Player->GetActorLocation(),Player->GetActorRotation(),Params);
    if (!Duel) return;
    Duel->Finale = this;
    CounterCaster = Player;
    Duel->LockParticipant(*Player, *PC);
    DuelForward=(GetOwner()->GetActorLocation()-Player->GetActorLocation()).GetSafeNormal2D();
    ProtectedASC = ASC;
    ASC->AddLooseGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Buff.Invulnerable")),1,EGameplayTagReplicationState::TagAndCountToAll);
    ClashPoint = CounterPalm()+(FVector(FireOrigin)-CounterPalm()).GetClampedToMaxSize(FirstContactDistance);
    ForceNetUpdate();
}

void AWHLichRainFinale::EndDuel()
{
    DuelPoseTarget=nullptr;
    if (ProtectedASC.IsValid())
        ProtectedASC->RemoveLooseGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Buff.Invulnerable")),1,EGameplayTagReplicationState::TagAndCountToAll);
    ProtectedASC.Reset();
    if (IsValid(Duel)) Duel->Destroy();
    Duel=nullptr;
    CounterCaster=nullptr;
    ForceNetUpdate();
}

void AWHLichRainFinale::RenderCounterStream(const FVector& Hand, const FVector& End, float Age)
{
    const FVector Axis=(End-Hand).GetSafeNormal();
    if (ShownClashTaps!=ClashTaps)
    {
        // Only an accepted tap sends a palm pulse; decay just resyncs the count.
        if (ClashTaps>ShownClashTaps) PulseStart=Age;
        ShownClashTaps=ClashTaps;
    }
    // Replicated victory time keeps the final pulse in sync with the impact burst.
    const float PulseAge=bCounterWon ? CounterAge() : Age-PulseStart;
    const float TravelTime=bCounterWon ? CounterWaveTime : .17f;
    const float Travel=FMath::Clamp(PulseAge/TravelTime,0.f,1.f);
    const float Distance=FVector::Distance(Hand,End);
    const float PalmGap=FMath::Min(12.f,Distance*.2f);
    const FVector Origin=Hand+Axis*PalmGap;
    const FQuat Basis=FRotationMatrix::MakeFromZX(Axis,FVector::CrossProduct(FVector::UpVector,Axis)).ToQuat();
    PalmPulse->SetVisibility(!bCounterWon && PulseAge>=0.f && PulseAge<TravelTime && ClashTaps>0);
    const float Width=FMath::Lerp(.08f,bCounterWon ? 1.32f : .14f+.32f*ClashTaps/AWHLichBeamDuel::Required,Travel);
    PalmPulse->SetWorldTransform(FTransform(Basis,FMath::Lerp(Origin,End,Travel),FVector(Width,Width,Width*.58f)));

    const float IncomingRadius=StreamRadius*LastStandBeamScale*(.33f+.67f+.10f*FMath::Sin(DuelShotAge()*38.f));
    const float Yield=FMath::SmoothStep(BeamArrival,BraceEnd,DuelShotAge());
    const float Recover=FMath::SmoothStep(0.f, CounterWaveTime, CounterAge());
    const float LaneLength = FVector::Distance(Hand, FVector(FireOrigin));
    const float Leverage = FMath::SmoothStep(7.f, FMath::Max(8.f, LaneLength * .10f), Distance);
    const float BracedRadius = FMath::Min(Distance * .32f, FMath::Lerp(4.f, IncomingRadius * .40f, Leverage));
    const float HeldRadius = FMath::Lerp(IncomingRadius * .72f, BracedRadius, Yield) + IncomingRadius * .58f * Recover;
    const float WonRadius=StreamRadius*LastStandBeamScale*1.24f;
    // The trailing edge, not the leading crest, reaches the contact at the push time.
    const float Front=bCounterWon ? CounterAge()/CounterWaveTime*1.9f : 0.f;
    auto PressureAt=[Front](float Along)
    {
        return FMath::Lerp(FMath::SmoothStep(0.f,1.90f,Front),FMath::SmoothStep(0.f,.90f,Front-Along),.22f);
    };
    const float Radius=FMath::Lerp(HeldRadius,WonRadius,PressureAt(1.f));
    const float Taper=1.f-FMath::SmoothStep(BeamImpactTime-.2f,BeamImpactTime,CounterAge());
    const float TipRadius=Radius*FMath::Lerp(1.f,BeamTipProfile(1.f),Taper);
    const float PlayerDepth=FMath::Min((Distance-PalmGap)*.12f, Radius*.12f);
    auto* StreamMID=Cast<UMaterialInstanceDynamic>(CounterSheath->GetMaterial(0));
    if (!StreamMID)
    {
        StreamMID=CounterSheath->CreateDynamicMaterialInstance(0);
        PlayerContactCap->SetMaterial(0,StreamMID);
    }
    if (StreamMID)
    {
        StreamMID->SetVectorParameterValue(TEXT("DuelContactWorld"),FLinearColor(End));
        StreamMID->SetVectorParameterValue(TEXT("DuelContactAxis"),FLinearColor(Axis));
        StreamMID->SetScalarParameterValue(TEXT("DuelContactWidth"),Radius);
        StreamMID->SetScalarParameterValue(TEXT("DuelSurgeTravel"),-2.f);
        StreamMID->SetScalarParameterValue(TEXT("DuelStreamLength"),Distance-PalmGap);
    }
    // Let the translucent streams overlap across a short interval along the firing axis.
    const float BlendLength=Radius*.38f;
    if (!PlayerContactCap->GetNumSections()) BuildContactBevel(*PlayerContactCap);
    // A shallow opaque lens inside the bevel seals the contact face in axial views.
    PlayerContactCap->SetWorldTransform(FTransform(Basis,End+Axis*(BlendLength-PlayerDepth),
        FVector(TipRadius,TipRadius,PlayerDepth)));
    if (!CounterSheath->GetNumSections()) BuildJetMouth(*CounterSheath);
    const auto* Section=CounterSheath->GetProcMeshSection(0);
    StreamVertices.SetNumUninitialized(Section->ProcVertexBuffer.Num());
    const float Reach=Distance-PalmGap-PlayerDepth+BlendLength;
    for (int32 I=0; I<StreamVertices.Num(); ++I)
    {
        const auto& V=Section->ProcVertexBuffer[I];
        const float U=V.UV0.Y;
        // Place more rings at the hand even when the beam spans the room.
        const float Along=U*U/(U*U+FMath::Square(1.f-U));
        const float Z=Along*Reach;
        const float Nozzle=FMath::SmoothStep(0.f,FMath::Min(Reach*.38f, FMath::Max(44.f,Radius*1.85f)),Z);
        const float CrestOffset=(Along-PulseAge/.17f)/.24f;
        const float Compression=bCounterWon ? 1.f : 1.f+.045f*Recover*FMath::Exp(-CrestOffset*CrestOffset);
        const float LocalRadius=Compression*FMath::Lerp(FMath::Min(7.f,HeldRadius),FMath::Lerp(HeldRadius,WonRadius,PressureAt(Along)),Nozzle);
        StreamVertices[I]=V.Normal*(LocalRadius*FMath::Lerp(1.f,BeamTipProfile(Along),Taper))+FVector::UpVector*Z;
    }
    CounterSheath->UpdateMeshSection(0,StreamVertices,{},{},{},{});
    CounterSheath->SetWorldTransform(FTransform(Basis,Origin));
}

void AWHLichRainFinale::RenderClashWind(const FVector& Hand, const FVector& Contact, float Age)
{
    constexpr int32 Streaks = 22, Segments = 12, Rows = 3;
    const FVector Axis = (Palm() - Hand).GetSafeNormal();
    FVector Side = FVector::CrossProduct(FVector::UpVector, Axis).GetSafeNormal();
    const FVector Up = FVector::CrossProduct(Axis, Side);
    const float Surge = FMath::SmoothStep(.04f, .48f, CounterAge());
    const float Tap = ClashTaps ? 1.f - FMath::SmoothStep(.08f, .33f, Age - PulseStart) : 0.f;
    const float Send = FMath::Lerp(.48f * Tap, 1.f, Surge);
    const float Radius = StreamRadius * LastStandBeamScale;
    const float Reach = FVector::Distance(Hand, Contact);
    ClashWind->SetWorldLocationAndRotation(Hand, FQuat::Identity);
    const bool First = !ClashWind->GetNumSections();
    TArray<int32> Triangles;
    WindPositions.SetNumUninitialized(Streaks * (Segments + 1) * Rows);
    WindColors.SetNumUninitialized(WindPositions.Num());
    for (int32 I = 0; I < Streaks; ++I)
    {
        const bool Outgoing = I % 2 != 0;
        const float Strength = Outgoing ? Send : 1.f - Send;
        const float Cycle = Age * (.94f + .11f * (I % 5)) + I * .618034f;
        const float Phase = FMath::Frac(Cycle);
        const float Angle = I * 2.4f + .56f * FMath::Sin(FMath::FloorToFloat(Cycle) + I);
        const float Span = .24f + .04f * (I % 4);
        const FLinearColor Tint = Outgoing ? FLinearColor(.69f,.70f,.72f) : FLinearColor(.58f,.59f,.61f);
        for (int32 J = 0; J <= Segments; ++J)
        {
            const float S = float(J) / Segments;
            const float T = FMath::Clamp(Phase * (1.f + Span) - Span * (1.f - S), 0.f, 1.f);
            const float Bend = Angle + .65f*T + .17f*FMath::Sin(5.f*T + I);
            const FVector Radial = Side*FMath::Cos(Bend) + Up*FMath::Sin(Bend);
            const float Gap = Radius * (.72f + .2f*(I%3));
            const FVector Center = Outgoing
                ? Axis * (T * FMath::Clamp(Reach + 125.f, 300.f, 1500.f)) + Radial * (Gap + 26.f*FMath::Sin(PI*T))
                : Contact - Hand - Axis * (T*(260.f + 28.f*(I%4))) + Radial * (Gap*.65f + 130.f*FMath::Sin(1.5f*T));
            const float Feather = FMath::Sin(PI*S);
            const float Alpha = Strength * Feather * FMath::SmoothStep(0.f,.1f,T) * (1.f-FMath::SmoothStep(.77f,1.f,T));
            const int32 K = (I*(Segments+1) + J)*Rows;
            for (int32 R = 0; R < Rows; ++R)
            {
                WindPositions[K+R] = Center + Radial*((R-1)*Feather*(3.f + I%5));
                WindColors[K+R] = Tint.CopyWithNewOpacity(R == 1 ? Alpha*.46f : 0.f);
                if (First && J < Segments && R < Rows-1)
                {
                    const int32 V = K+R;
                    Triangles.Append({V,V+Rows,V+1,V+1,V+Rows,V+Rows+1});
                }
            }
        }
    }
    if (First) ClashWind->CreateMeshSection_LinearColor(0, WindPositions, Triangles, {}, {}, WindColors, {}, false);
    else ClashWind->UpdateMeshSection_LinearColor(0, WindPositions, {}, {}, WindColors, {});
}

void AWHLichRainFinale::RenderImpactBursts(const FVector& End, const FQuat& Basis, float Age)
{
    const bool bSurge=bCounterWon && CounterAge()>=CounterWaveTime;
    const bool bFirstSurge=bSurge && !bSurgeBurst;
    if (bFirstSurge)
        UGameplayStatics::PlaySoundAtLocation(this, CounterImpact, End, .85f, .93f);
    const uint8 ImpactAccent=FMath::Min<int32>(3, ClashTaps / (AWHLichBeamDuel::Required / 3));
    const bool bAccent=ImpactAccent > LastImpactBeat && Age >= NextBurstAge;
    if (Age>=NextBurstAge || bFirstSurge || bAccent)
    {
        FImpactBurst& Burst=Bursts[NextBurst++ % BurstSlots];
        Burst.Origin=End;
        Burst.Basis=Basis;
        Burst.Birth=Age;
        Burst.Strength=bFirstSurge ? 1.65f : (bAccent ? .80f+.40f*(LastImpactBeat+1) : .32f+.55f*ClashTaps/AWHLichBeamDuel::Required);
        if (bAccent)
        {
            ++LastImpactBeat;
            UE_LOG(LogTemp,Verbose,TEXT("Beam clash shockfront beat %d"),int32(LastImpactBeat));
        }
        NextBurstAge=Age+.24f+.055f*FMath::Sin(NextBurst*2.4f);
        bSurgeBurst=bSurge;
    }
    constexpr int32 Embers=13;
    while (ClashSparks->GetInstanceCount()<BurstSlots*Embers)
        ClashSparks->AddInstance(FTransform::Identity);
    while (ClashRings->GetInstanceCount()<BurstSlots)
        ClashRings->AddInstance(FTransform::Identity);
    for (int32 Slot=0; Slot<BurstSlots; ++Slot)
    {
        const FImpactBurst& Burst=Bursts[Slot];
        const float Dt=Age-Burst.Birth;
        // Three strong fronts expand in quick succession. The smaller discharges between them
        // stay at the contact point and leave a gap before the next major beat.
        const bool bStrong=Burst.Strength>1.f;
        const float RingT=FMath::Clamp(Dt/(bStrong ? .38f : .24f),0.f,1.f);
        // The ring must clear the silhouettes of both beams before it fades.
        const float ContactScale=FMath::Max(.85f, StreamRadius*LastStandBeamScale/50.f);
        const float RingSize=ContactScale*FMath::Lerp(.5f,bStrong ? 3.5f : 1.20f,1.f-FMath::Square(1.f-RingT));
        const float RingAlpha=(bStrong ? 1.f : .26f)*(1.f-FMath::SmoothStep(.42f,1.f,RingT));
        ClashRings->SetCustomDataValue(Slot,0,RingAlpha,false);
        ClashRings->UpdateInstanceTransform(Slot,FTransform(Burst.Basis,Burst.Origin,FVector(RingSize,RingSize,1)),
            true,Slot==BurstSlots-1,true);
        FRandomStream Rng(937*Slot+FMath::RoundToInt(Burst.Birth*100.f));
        for (int32 I=0; I<Embers; ++I)
        {
            const float Angle=Rng.FRandRange(0.f,2.f*PI);
            const float Axial=bStrong ? Rng.FRandRange(.35f,1.12f) : Rng.FRandRange(-.80f,-.12f);
            const FVector Dir=Burst.Basis.RotateVector(FVector(FMath::Cos(Angle),FMath::Sin(Angle),Axial).GetSafeNormal());
            const float Speed=Rng.FRandRange(230.f,510.f)*Burst.Strength;
            const float Life=Rng.FRandRange(.13f,.24f);
            const float T=FMath::Clamp(Dt/Life,0.f,1.f);
            const float Travel=Life*Speed*T*(1.f-.37f*T);
            const FVector Location=Burst.Origin+Dir*(5.f+Travel)-FVector::UpVector*(85.f*T*T);
            const FVector Motion=Dir*(Speed*(1.f-.74f*T))-FVector::UpVector*(170.f*T/Life);
            const float Size=Rng.FRandRange(.014f,.030f)*(1.f-T*T);
            const float Length=Rng.FRandRange(8.f,15.f)*Size*(1.f-.5f*T);
            const int32 Index=Slot*Embers+I;


            ClashSparks->UpdateInstanceTransform(Index,FTransform(FRotationMatrix::MakeFromZ(Motion).ToQuat(),Location,
                FVector(Size,Size,Length)),true,Index==BurstSlots*Embers-1,true);
        }
    }
}

// Animation, capsule travel and footfalls share this clock, including the input-gated hold.
float AWHLichRainFinale::DuelStrideClock(float Age) const
{
    if (StepShotAge < 0.f) return 0.f;
    if (ThirdStepAge >= 0.f) return 2.f + FMath::Clamp(Age - ThirdStepAge, 0.f, 1.f);
    if (SecondStepAge >= 0.f) return 1.f + FMath::Clamp(Age - SecondStepAge, 0.f, 1.f);
    return FMath::Clamp(Age - StepShotAge, 0.f, 1.f);
}

void AWHLichRainFinale::PlayDuelVoice(USoundWave* Sound, float Gain, float Offset) const
{
    if (!IsValid(DuelPoseTarget) || !Sound || GetNetMode()==NM_DedicatedServer) return;
    if (DuelPoseTarget->IsLocallyControlled())
        UGameplayStatics::PlaySound2D(this, Sound, Gain, 1.f, Offset);
    else
        UGameplayStatics::PlaySoundAtLocation(this, Sound, DuelPoseTarget->GetPawnViewLocation(),
            FRotator::ZeroRotator, Gain, 1.f, Offset, GetDefault<UWHAudioSettings>()->GetFootstepAttenuation());
}

void AWHLichRainFinale::PlayGroundedDuelStep(float StepAge)
{
    if (!IsValid(DuelPoseTarget) || GetNetMode() == NM_DedicatedServer) return;
    auto* Mesh = DuelPoseTarget->GetMesh();
    if (!Mesh) return;
    const uint8 Step = StepAge >= 2.65f ? 3 : (StepAge >= 1.65f ? 2 : (StepAge >= .65f ? 1 : 0));
    FCollisionQueryParams Query(SCENE_QUERY_STAT(DuelFootPlant),false,DuelPoseTarget);
    Query.AddIgnoredActor(this);
    float Gap[2] = {MAX_flt, MAX_flt};
    FVector Contacts[2] = {};
    for (int32 Side=0; Side<2; ++Side)
    {
        const bool Left = Side == 0;
        const FName Heel = Left ? TEXT("Foot_L") : TEXT("Foot_R");
        const FName Toe = Left ? TEXT("Toe_L") : TEXT("Toe_R");
        if (!Mesh->DoesSocketExist(Heel) || !Mesh->DoesSocketExist(Toe)) continue;
        // Local sole landmarks sampled from the battle mage's shoe mesh.
        const FVector SolePoints[] = {
            Mesh->GetSocketTransform(Heel).TransformPosition(FVector(Left ? 1.565 : -1.565,-1.042,-13.886)),
            Mesh->GetSocketTransform(Toe).TransformPosition(FVector(Left ? 1.802 : -1.802,-.551,-9.490))};
        for (const FVector& Sole : SolePoints)
        {
            FHitResult Hit;
            if (!GetWorld()->LineTraceSingleByChannel(Hit,Sole+FVector::UpVector*12.f,Sole-FVector::UpVector*35.f,
                ECC_Visibility,Query) || !DuelPoseTarget->GetCharacterMovement()->IsWalkable(Hit)) continue;
            const float Height = Sole.Z-Hit.ImpactPoint.Z;
            if (Height < Gap[Side]) { Gap[Side]=Height; Contacts[Side]=Hit.ImpactPoint; }
        }
    }
    const float Lowest=FMath::Min(Gap[0],Gap[1]);
    if (Lowest == MAX_flt) return;
    if (!GroundedMesh.IsValid())
    {
        GroundedMesh=Mesh;
        GroundBaseZ=Mesh->GetRelativeLocation().Z;
    }
    const float ParentScale=FMath::Max(.01f,FMath::Abs(Mesh->GetAttachParent()->GetComponentScale().Z));
    FVector Relative=Mesh->GetRelativeLocation();
    const float TargetZ=FMath::Clamp(float(Relative.Z)-Lowest/ParentScale,GroundBaseZ-12.f/ParentScale,GroundBaseZ+8.f/ParentScale);
    Relative.Z=FMath::FInterpTo(float(Relative.Z),TargetZ,GetWorld()->GetDeltaSeconds(),18.f);
    Mesh->SetRelativeLocation(Relative);
    const int32 LandingSide = Step == 2 ? 1 : 0;
    if (Step <= StepsHeard || Gap[LandingSide]>1.5f) return;
    StepsHeard = Step;
    PlayDuelVoice(Step == 2 ? EffortB.Get() : EffortA.Get(), Step == 3 ? 1.35f : 1.2f);
    const UWHAudioSettings* Audio = GetDefault<UWHAudioSettings>();
    if (USoundBase* Sound = Audio->GetFootstepSound(EWHFootstepType::Walk))
        UGameplayStatics::PlaySoundAtLocation(this,Sound,Contacts[LandingSide],FRotator::ZeroRotator,
            Step == 3 ? 1.22f : 1.10f,1.f,0.f,Audio->GetFootstepAttenuation());
    UE_LOG(LogTemp, Verbose, TEXT("Lich duel plant %d: sole gap %.2f cm"),Step,Gap[LandingSide]);
}

void AWHLichRainFinale::UpdateCounterBeam(const TArray<ACharacter*>& Players)
{
    if (!Duel) return;
    if (!Players.Contains(CounterCaster.Get()) || CounterCaster->GetController()!=Duel->GetOwner())
    {
        EndDuel();
        return;
    }
    const float Age=DuelShotAge();
    const float Yield=FMath::SmoothStep(BeamArrival,BraceEnd,Age);
    constexpr float TapRiseSpeed = 12.f; // exponential rate toward the pushed position
    const float PressureDt = LastPressureAge >= 0.f ? FMath::Max(0.f, Age - LastPressureAge) : 0.f;
    LastPressureAge = Age;
    // The pressure shown at the clash is the duel progress itself: taps push it out,
    // idle decay on the server pulls both back together.
    Duel->DecayTaps(PressureDt);
    ClashTaps = Duel->Taps;
    const float PressureTarget = ClashTaps * AWHLichBeamDuel::CentimetersPerTap;
    TapPressureOffset = PressureTarget > TapPressureOffset
        ? FMath::FInterpTo(TapPressureOffset, PressureTarget, PressureDt, TapRiseSpeed)
        : FMath::FInterpConstantTo(TapPressureOffset, PressureTarget, PressureDt,
            AWHLichBeamDuel::DecayTapsPerSecond * AWHLichBeamDuel::CentimetersPerTap);
    if (SecondStepAge < 0.f && StepShotAge >= 0.f && Age-StepShotAge >= 1.15f &&
        Duel->ProgressPercent() >= 53)
    {
        SecondStepAge = Age;
        ForceNetUpdate();
    }
    if (ThirdStepAge < 0.f && SecondStepAge >= 0.f && Age - SecondStepAge >= 1.15f &&
        Duel->ProgressPercent() >= 80)
    {
        ThirdStepAge = Age;
        ForceNetUpdate();
    }
    if (!bCounterWon && Duel->Taps >= AWHLichBeamDuel::Required && DuelStrideClock(Age) >= 2.88f)
    {
        bCounterWon=true;
        UWHMonsterAudioComponent::Emit(GetOwner(), TEXT("FinalFarewell"), GetOwner()->GetActorLocation());
        WinShotAge=Age;
        ForceNetUpdate();
    }
    const float Elapsed=CounterAge();
    if (StepShotAge < 0.f && Duel->ProgressPercent() >= 26)
    {
        StepShotAge = Age;
        ForceNetUpdate();
    }
    const float StepAge = DuelStrideClock(Age);
    static const FName TravelCurve(TEXT("DuelPlantTravel"));
    const float Travel = DuelPush && StepShotAge >= 0.f ? DuelPush->EvaluateCurveData(TravelCurve,
        FAnimExtractContext(double(DuelPush->GetPlayLength() * StepAge / 3.f))) * CounterCaster->GetMesh()->GetComponentScale().Y : 0.f;
    const float FootTravel = -42.f * Yield + Travel;
    if (!FMath::IsNearlyEqual(FootTravel,LastFootTravel))
    {
        CounterCaster->AddActorWorldOffset(DuelForward*(FootTravel-LastFootTravel),true);
        LastFootTravel=FootTravel;
        // During the clash normal walking floor adjustment is suspended.
        auto* Move=CounterCaster->GetCharacterMovement();
        FFindFloorResult Floor;
        Move->FindFloor(CounterCaster->GetActorLocation(),Floor,false);
        if (Floor.IsWalkableFloor())
        {
            const float Dz=2.15f-Floor.GetDistanceToFloor();
            if (FMath::Abs(Dz)>.1f && FMath::Abs(Dz)<=Move->MaxStepHeight)
                CounterCaster->AddActorWorldOffset(FVector::UpVector*Dz,true);
        }
    }
    if (bCounterWon)
    {
        constexpr float BreakPoint=.70f;
        const float Windup=BreakthroughTime;
        const float Runup=FMath::Clamp(Elapsed/Windup,0.f,1.f);
        PushProgress=BreakPoint*Runup*Runup;
        if (Elapsed>BreakthroughTime)
        {
            const float Duration=BeamImpactTime-BreakthroughTime;
            const float T=FMath::Clamp((Elapsed-BreakthroughTime)/Duration,0.f,1.f);
            // Carry the incoming speed through the threshold; accelerate all the way to impact.
            const float LinearTravel=2.f*BreakPoint*Duration/Windup;
            PushProgress=BreakPoint+LinearTravel*T+(1.f-BreakPoint-LinearTravel)*T*T;
        }
    }
    else
    {
        // Before breakthrough the clash follows the current pressure at the hand.
        PushProgress = 0.f;
    }
    const FVector Hand=CounterPalm();
    const FVector BeamPath = FVector(FireOrigin) - Hand;
    // At 0% the clash stops this far in front of the palm. The lich front is about
    // StreamRadius*LastStandBeamScale (105 cm) wide, so a closer stop swallows the player.
    constexpr float BracedGap = 150.f;
    // Push range is still measured from the palm, so large rooms keep the same visible push.
    constexpr float PalmGap = 7.f;
    constexpr float HoldingTravel = (AWHLichBeamDuel::Required - 1) * AWHLichBeamDuel::CentimetersPerTap;
    // Show the push early in the struggle, even when the lich casts across a large room.
    const float Effort = FMath::Clamp(TapPressureOffset / HoldingTravel, 0.f, 1.f);
    const float LaneTravel = FMath::Max(0.f, float(BeamPath.Size()) * .10f - PalmGap);
    // Thirty sustained taps regain the contact distance seen one second into the clash.
    constexpr float RallyPressure = 30.f * AWHLichBeamDuel::CentimetersPerTap;
    const float RallyDistance = FMath::Lerp(FirstContactDistance, BracedGap, FMath::SmoothStep(BeamArrival, BraceEnd, 1.f));
    const float RallyBonus = FMath::Max(0.f, RallyDistance - BracedGap - RallyPressure);
    const float RallyTravel = TapPressureOffset + RallyBonus * FMath::SmoothStep(0.f, RallyPressure, TapPressureOffset);
    const float Advance = FMath::Max(RallyTravel, LaneTravel * (1.f - FMath::Square(1.f - Effort)));
    const FVector Near = Hand + BeamPath.GetClampedToMaxSize(FMath::Lerp(FirstContactDistance, BracedGap, Yield) + Advance);
    FVector Target=FireOrigin;
    if (bCounterWon && Elapsed>.52f)
        if (const auto* AI=GetOwner()->FindComponentByClass<UWHLichCombatAI>())
            if (const auto* Form=AI->GetReaperVisual(); Form && Form->DoesSocketExist(TEXT("Bip001-Spine2")))
                Target=FMath::Lerp(Target,Form->GetSocketLocation(TEXT("Bip001-Spine2")),FMath::SmoothStep(.52f,BeamImpactTime,Elapsed));
    ClashPoint=FMath::Lerp(Near,Target,PushProgress);
    if (!bCounterWon || Elapsed<BeamImpactTime) return;
    if (!bCheckedWall)
    {
        bCheckedWall=true;
        WallStart=Target;
        const FVector Axis=(Target-Hand).GetSafeNormal();
        WallStop=Target+Axis*10000.f;
        FCollisionObjectQueryParams Objects(ECC_WorldStatic);
        Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(LichCounterWall),true,this);
        Query.AddIgnoredActor(GetOwner());
        for (const ACharacter* Player : Players) Query.AddIgnoredActor(Player);
        TArray<FHitResult> Hits;
        GetWorld()->LineTraceMultiByObjectType(Hits,Target,WallStop,Objects,Query);
        for (const FHitResult& Hit : Hits)
        {
            if (!Cast<UStaticMeshComponent>(Hit.GetComponent()) ||
                Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn)!=ECR_Block) continue;
            WallStop=Hit.ImpactPoint;
            CounterWallNormal=Hit.ImpactNormal;
            UE_LOG(LogTemp,Display,TEXT("Counterbeam impact surface %s.%s at %s beyond lich %.0f cm normal %s"),
                *GetNameSafe(Hit.GetActor()),*GetNameSafe(Hit.GetComponent()),*WallStop.ToString(),Hit.Distance,*Hit.ImpactNormal.ToString());
            ForceNetUpdate();
            break;
        }
    }
    ClashPoint=FMath::Lerp(WallStart,WallStop,FMath::SmoothStep(BeamImpactTime,BeamImpactTime+.45f,Elapsed));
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
    if (bVictoryCommitted && (!IsValid(Duel) || !Players.Contains(CounterCaster.Get()) ||
        !IsValid(CounterCaster->GetController()) || CounterCaster->GetController()!=Duel->GetOwner()))
    {
        Destroy();
        return;
    }
    if(Players.IsEmpty()){Destroy();return;}
    if (StormActive(Age)) UpdateStorm(Age,Players);
    if(!Players.Contains(Cast<ACharacter>(Aim.Get()))) Aim=Players[0];
    if(Beat<=ELichRainBeat::Aim)
    {
        const FVector ToTarget=Aim->GetActorLocation()-Boss->GetActorLocation();
        const float Error=FMath::FindDeltaAngleDegrees(WHLichFacing::Forward(*Boss).Rotation().Yaw,ToTarget.Rotation().Yaw);
        const float Step=FMath::Max(1.f,AI->FacingTurnRate)*GetWorld()->GetDeltaSeconds();
        Boss->AddActorWorldRotation(FRotator(0,FMath::Clamp(Error,-Step,Step),0));
    }
    if(!bLastStand && Beat==ELichRainBeat::Rain && Age>=RainSeconds-Warn)
    {
        Beat=ELichRainBeat::Aim;
        if (!AI->IsTransformedReaper()) Spell->PlayCast(BeamCastAnimation ? BeamCastAnimation.Get() : Spell->CastAnimation.Get(),1.f);
        ForceNetUpdate();
    }
    const auto SelectVisibleTarget = [&]() -> ACharacter*
    {
        const auto Visible = [&](const ACharacter& P)
        {
            return HasDuelClearance(*this, FireOrigin, P.GetActorLocation() + FVector::UpVector * 22.f);
        };
        auto* Preferred = Cast<ACharacter>(Aim.Get());
        if (Preferred && Players.Contains(Preferred) && Visible(*Preferred)) return Preferred;
        for (auto* Candidate : Players)
            if (Candidate != Preferred && Visible(*Candidate)) return Candidate;
        return nullptr;
    };
    const auto SetShotLine = [&](const FVector& Through)
    {
        const FVector Dir = (Through - FireOrigin).GetSafeNormal();
        const FVector Far = FireOrigin + Dir * FMath::Max(2000.f, 4.f * Extent.Size());
        FHitResult Wall;
        const bool bHit = TraceBeamCover(*this, FireOrigin, Far, Wall);
        BeamEnd = bHit ? Wall.ImpactPoint : Far;
        GroundHitNormal = bHit && Wall.ImpactNormal.Z > .55f ? Wall.ImpactNormal : FVector::ZeroVector;
    };
    if (bLastStand && ((Beat == ELichRainBeat::Rain && Age >= RainSeconds-Warn) ||
        Beat == ELichRainBeat::WaitingForTarget))
    {
        if (Age < NextSightCheck) return;
        FireOrigin = Palm();
        auto* Visible = SelectVisibleTarget();
        if (!Visible)
        {
            Beat = ELichRainBeat::WaitingForTarget;
            NextSightCheck = Age + .1f;
            return;
        }
        Aim = Visible;
        RainSeconds = Age + Warn;
        UWHMonsterAudioComponent::Emit(GetOwner(), TEXT("DuelAim"), GetOwner()->GetActorLocation());
        Beat = ELichRainBeat::Aim;
        ForceNetUpdate();
    }
    if(Beat==ELichRainBeat::Aim)
    {
        FireOrigin=Palm();
        if (bLastStand)
        {
            auto* Visible = SelectVisibleTarget();
            if (!Visible) { WaitForDuelTarget(Age); return; }
            Aim = Visible;
        }
        SetShotLine(Aim->GetActorLocation() + FVector::UpVector * 22.f);
        if(Age>=RainSeconds-BeamAimLockSeconds)
        {
            Beat=ELichRainBeat::Locked;
            if (bLastStand) DuelPoseTarget=Cast<ACharacter>(Aim.Get());
            ForceNetUpdate();
        }
    }
    if(Beat==ELichRainBeat::Locked && Age>=RainSeconds)
    {
        if (!bLastStand) ClearHands();
        Beat=ELichRainBeat::Fire; FireOrigin=Palm();
        if (bLastStand)
        {
            if (auto* Visible = SelectVisibleTarget())
            {
                Aim = Visible;
                SetShotLine(Visible->GetActorLocation() + FVector::UpVector * 22.f);
                BeginDuel(Visible);
            }
            if (!Duel) { WaitForDuelTarget(Age); return; }
            DuelPoseTarget=CounterCaster;
            UWHMonsterAudioComponent::Emit(GetOwner(), TEXT("DuelFire"), GetOwner()->GetActorLocation());
        }
        ForceNetUpdate();
    }
    const float FireEnd=bLastStand ? StormEndTime() : RainSeconds+Fire;
    if(Beat==ELichRainBeat::Fire && Age<FireEnd)
    {
        if (Duel && !bCounterWon && Age>=RainSeconds+DuelWindow && Duel->Taps<AWHLichBeamDuel::Required)
        {
            // Snapshot the losing shot before releasing the pawn. This tail is cosmetic.
            if (!IsValid(CounterCaster)) { WaitForDuelTarget(Age); return; }
            const FVector Through = CounterCaster->GetActorLocation() + FVector::UpVector * 22.f;
            const FVector Axis = (Through - FireOrigin).GetSafeNormal();
            ClashPoint = Through;
            const FVector Far = Through + Axis * FMath::Max(2500.f, 4.f * Extent.Size());
            FHitResult Surface;
            const bool bImpact = TraceBeamCover(*this, FireOrigin, Far, Surface);
            FailedShotHit = bImpact ? Surface.ImpactPoint : Far;
            FailedHitNormal = bImpact ? Surface.ImpactNormal : FVector::ZeroVector;
            FailedShotAge = Age;
            UE_LOG(LogTemp, Verbose, TEXT("Failed counterbeam through %s, hit %s at %s normal %s"),
                *Through.ToString(), *GetNameSafe(Surface.GetComponent()), *FVector(FailedShotHit).ToString(), *FVector(FailedHitNormal).ToString());
            if (ProtectedASC.IsValid())
            {
                const auto Health = UWHCharacterAttributeSet::GetHealthAttribute();
                const float Before = ProtectedASC->GetNumericAttribute(Health);
                ProtectedASC->ApplyModToAttributeUnsafe(Health, EGameplayModOp::Additive, -.9f * Before);
                UE_LOG(LogTemp, Verbose, TEXT("Beam duel timeout HP %.3f -> %.3f"), Before, ProtectedASC->GetNumericAttribute(Health));
            }
            // Throw the loser to the burst point; every machine plays the fall from FailedShotAge.
            DefeatVictim = CounterCaster;
            DefeatStart = CounterCaster->GetActorLocation();
            DefeatLanding = FindDefeatLanding(*CounterCaster, Axis);
            // Hand the camera to the defeat shot instead of tearing it down; EndDuel then skips it.
            // It also keeps the loser locked until they are back on their feet.
            if (IsValid(Duel))
            {
                Duel->BeginDefeatView(FVector(FireOrigin), FVector(FailedShotHit), DefeatTotalSeconds() + DefeatViewTail);
                DefeatedDuel = Duel;
                Duel = nullptr;
            }
            // Keep the duel's invulnerability through the fall; EndDuel would drop it here.
            // The defeat cost above is applied directly and is not blocked by it.
            ReleaseDefeatProtection();
            DefeatProtectedASC = ProtectedASC;
            ProtectedASC.Reset();
            WaitForDuelTarget(Age);
            // Do not aim the next duel while the loser is still down.
            NextSightCheck = FMath::Max(NextSightCheck, Age + DefeatTotalSeconds() + .3f);
            return;
        }
        if (Duel) UpdateCounterBeam(Players);
        if (bLastStand && !Duel) { WaitForDuelTarget(Age); return; }
        const FVector Path = (bLastStand && IsValid(CounterCaster) ? FVector(ClashPoint) : FVector(BeamEnd)) - FireOrigin;
        const FVector Front = FireOrigin + Path.GetSafeNormal() * BeamTravel(Age - RainSeconds, Path.Size(), bLastStand);
        TSet<TWeakObjectPtr<ACharacter>> StillInBeam;
        for(auto* P:Players)
        {
            if (bLastStand && P==CounterCaster) continue;
            const auto* Cap=P->GetCapsuleComponent();
            const FVector Axis=FVector::UpVector*(Cap->GetScaledCapsuleHalfHeight()-Cap->GetScaledCapsuleRadius());
            FVector A,B; FMath::SegmentDistToSegmentSafe(FireOrigin,Front,P->GetActorLocation()-Axis,P->GetActorLocation()+Axis,A,B);
            if(FVector::Dist(A,B)>(bLastStand ? StreamRadius*LastStandBeamScale : BeamWidth)+Cap->GetScaledCapsuleRadius()) continue;
            auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(P);
            if(!ASC || FWHCombatStatics::IsInvulnerable(ASC)||ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging")))) continue;
            FHitResult Cover;
            if (bLastStand && TraceBeamCover(*this, FireOrigin, B, Cover)) continue;
            if (CursedByBeam.Contains(P)) StillInBeam.Add(P);
            if (bLastStand)
            {
                if (Age < NextBeamHit.FindRef(P)) continue;
                NextBeamHit.Add(P, Age + FMath::Max(.05f, Spell->FinaleHitInterval));
            }
            else
            {
                constexpr float SidePushSpeed = 180.f; // cm/s
                FVector Side = FVector::CrossProduct(FVector::UpVector, Path).GetSafeNormal2D();
                if (Side.IsNearlyZero())
                    Side = (P->GetActorLocation() - FireOrigin).GetSafeNormal2D(UE_SMALL_NUMBER, FVector::RightVector);
                if (FVector::DotProduct(P->GetActorLocation() - FireOrigin, Side) < 0.f)
                    Side *= -1.f;
                P->AddActorWorldOffset(Side * SidePushSpeed * GetWorld()->GetDeltaSeconds(), true);
                if (FinaleHitPlayers.Contains(P)) continue;
                FinaleHitPlayers.Add(P);
            }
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
    if(Beat==ELichRainBeat::Fire && ((Age>=FireEnd) || (bCounterWon && CounterAge()>=CounterEnd)))
    {
        ReleaseBeamCurses();
        if (bLastStand)
        {
            if (bCounterWon && IsValid(CounterCaster))
            {
                const FVector Center=AI->CombatArena->Bounds->GetComponentLocation();
                FVector Altar=Center+DuelForward*AI->CombatArena->Bounds->GetScaledBoxExtent().GetMin()*.75f;
                if (AActor* Room=AI->CombatArena->GetParentActor())
                {
                    const auto Spots=UWHRoomSpotComponent::FindSpots(Room,EWHRoomSpotType::Boss);
                    if (!Spots.IsEmpty()) Altar=Spots[0]->GetComponentLocation();
                    TInlineComponentArray<UStaticMeshComponent*> Meshes(Room);
                    for (const auto* Mesh : Meshes)
                    {
                        if (Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetFName()==TEXT("SM_Sarcophagus"))
                        {
                            const FVector ToAltar=(Mesh->Bounds.Origin-Center).GetSafeNormal2D();
                            const double Edge=FMath::Abs(ToAltar.X)*Mesh->Bounds.BoxExtent.X+FMath::Abs(ToAltar.Y)*Mesh->Bounds.BoxExtent.Y;
                            Altar=Mesh->Bounds.Origin-ToAltar*(Edge+190.f);
                            break;
                        }
                    }
                }
                auto Place=[&](ACharacter& Who,FVector Point,const FRotator& Facing)
                {
                    FCollisionQueryParams Query(SCENE_QUERY_STAT(LichFinalRest),false,this);
                    Query.AddIgnoredActor(Boss); Query.AddIgnoredActor(CounterCaster);
                    FHitResult Ground;
                    if (!GetWorld()->LineTraceSingleByChannel(Ground,Point+FVector::UpVector*260.f,
                            Point-FVector::UpVector*1800.f,ECC_Visibility,Query)) return;
                    Who.GetCharacterMovement()->StopMovementImmediately();
                    const FVector Dest=Ground.ImpactPoint+FVector::UpVector*(Who.GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2.f);
                    if (Who.TeleportTo(Dest,Facing)) Who.ForceNetUpdate();
                };
                FRotator Facing=(Altar-Center).Rotation(); Facing.Pitch=0.f;
                Place(*Boss,Altar,FRotator(0,Facing.Yaw+180.f,0));
                const float RestDistance = FMath::Min(420.f, float(FVector::Dist2D(Center, Altar)));
                Place(*CounterCaster, Altar - Facing.Vector() * RestDistance, Facing);
                if (auto* PC=Cast<APlayerController>(CounterCaster->GetController()))
                {
                    Facing.Pitch=-6.f;
                    PC->SetControlRotation(Facing);
                    PC->ClientSetRotation(Facing,true);
                }
                AI->SetFinalRestPose();
                UE_LOG(LogTemp,Display,TEXT("Lich final rest: center=%s player=%s altar=%s boss=%s"),
                    *Center.ToString(),*CounterCaster->GetActorLocation().ToString(),*Altar.ToString(),*Boss->GetActorLocation().ToString());
            }
            if (bCounterWon && bVictoryCommitted)
            {
                VictoryDissolveStart = GetWorld()->GetGameState()->GetServerWorldTimeSeconds();
                ForceNetUpdate();
                EndDuel();
                ClearHands();
                StopDuelPose();
                ReturnFromPalmPose();
                // The hit resolves now. Only the already visible spell surfaces survive death.
                Spell->Finale = nullptr;
                Spell->Casting = false;
                Spell->Aim.Reset();
                Spell = nullptr;
                ResolveCounterVictory();
                SetLifeSpan(6.6f);
                return;
            }
            EndDuel();
            ClearHands();
            ResolveCounterVictory();
            if (!IsActorBeingDestroyed()) Destroy();
            return;
        }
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
    // Shared rain materials read this per-primitive switch only during the final stand.
    constexpr int32 LastStandPaletteIndex = 6;
    if (bLastStand && !Charge->GetCustomPrimitiveData().Data.IsValidIndex(LastStandPaletteIndex))
    {
        TInlineComponentArray<UPrimitiveComponent*> Visuals(this);
        for (UPrimitiveComponent* Visual : Visuals)
        {
            Visual->SetCustomPrimitiveDataFloat(LastStandPaletteIndex, 1.f);
        }
    }
    RenderStorm(Age);
    const bool Wet=bLastStand ? StormActive(Age) : Beat<ELichRainBeat::Fire && Age<RainSeconds-1.f;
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
        RainMID->SetScalarParameterValue(TEXT("CycleDuration"),StormEndTime());
    }
    const bool Telegraph=Beat==ELichRainBeat::Aim || Beat==ELichRainBeat::Locked;
    constexpr float PierceTime = .18f;
    constexpr float TailEnd = .58f;
    constexpr float SmokeEnd = PierceTime + 3.4f;
    const float FailureAge = Age - FailedShotAge;
    const bool bFailureTail = Beat == ELichRainBeat::WaitingForTarget && FailureAge >= 0.f && FailureAge < TailEnd;
    const bool bFailureSmoke = FailureAge >= PierceTime && FailureAge < SmokeEnd && !FailedHitNormal.IsNearlyZero();
    const bool Firing = Beat == ELichRainBeat::Fire || bFailureTail;

    if (Beat != HeardBeat)
    {
        const APawn* Listener = UGameplayStatics::GetPlayerPawn(this, 0);
        const FVector Local = Listener ? GetActorTransform().InverseTransformPosition(Listener->GetActorLocation()) : FVector::ZeroVector;
        if (Listener && FMath::Abs(Local.X) < Extent.X + 900.f && FMath::Abs(Local.Y) < Extent.Y + 900.f)
        {
            if ((Telegraph && (HeardBeat == ELichRainBeat::Rain || HeardBeat == ELichRainBeat::WaitingForTarget)) || Beat == ELichRainBeat::Fire)
            {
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
        if (Beat == ELichRainBeat::WaitingForTarget)
        {
            LastImpactBeat = StepsHeard = ShownClashTaps = 0;
            PulseStart = -10.f;
        }
        if (Beat == ELichRainBeat::Recover || Beat == ELichRainBeat::WaitingForTarget)
        {
            BeamAudio->FadeOut(.12f, 0.f);
            BeamFlowAudio->FadeOut(.12f, 0.f);
        }
        HeardBeat = Beat;
    }
    Line->SetVisibility(Telegraph);
    const bool bDuelling=Firing && bLastStand && IsValid(CounterCaster);
    const bool bClashing=bDuelling && Age-RainSeconds>=BeamArrival;
    const float Recoil=bFailureTail ? FMath::SmoothStep(.30f,TailEnd,FailureAge) : FMath::SmoothStep(BreakthroughTime,BeamImpactTime,CounterAge());
    DenseBeam->SetVisibility(Firing && bLastStand);
    const bool bContactFire=bClashing && Recoil<.995f;
    if (!bContactFire)
    {
        for (const auto& Burst : ClashImpacts)
            if (Burst->IsActive()) Burst->DeactivateImmediate();
    }
    ClashWind->SetVisibility(bContactFire);
    const float FlightAge = Age - RainSeconds;
    const bool bPlayerStream = bDuelling && FlightAge >= HandLiftStart + .20f;
    CounterSheath->SetVisibility(bPlayerStream);
    if (!bClashing) PalmPulse->SetVisibility(false);
    ClashRings->SetVisibility(bClashing && Recoil<.9f);
    ClashSparks->SetVisibility(bClashing);
    CounterBeam->SetVisibility(bPlayerStream);
    ClashFlash->SetVisibility(bClashing);
    PlayerContactCap->SetVisibility(bPlayerStream);
    LichContactCap->SetVisibility(bClashing && Recoil<.995f);
    const FVector Start = bLastStand && Firing ? FVector(FireOrigin) : Palm();
    const FVector End = bFailureTail
        ? FMath::Lerp(FVector(ClashPoint), FVector(FailedShotHit), FMath::Clamp(FailureAge / PierceTime, 0.f, 1.f))
        : (bDuelling ? FVector(ClashPoint) : FVector(BeamEnd));
    if (bPlayerStream)
    {
        const FVector Hand = CounterPalm();
        const float Extension = FMath::SmoothStep(HandLiftStart + .20f, BeamArrival, FlightAge);
        const FVector Front = FMath::Lerp(Hand, End, FMath::Max(.002f, Extension));
        const FVector Axis = Front - Hand;
        CounterBeam->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Axis).ToQuat(),Hand+Axis*.5,
            FVector(.09f,.09f,Axis.Size()*.01f)));
        RenderCounterStream(Hand,Front,Age);
    }
    if (bClashing)
    {
        const FVector Hand = CounterPalm(), Axis = End - Hand;
        if (bContactFire) RenderClashWind(Hand, End, Age);
        if (bContactFire)
        {
            const float Strength=FMath::SmoothStep(8.f,290.f,float(Axis.Size()));
            const FVector Forward=Axis.GetSafeNormal();
            const float Separation=FMath::Lerp(27.f,66.f,Strength);
            const FVector PlayerOffset=Forward*FMath::Min(float(Axis.Size())*.08f,Separation);
            const FVector LichOffset=Forward*Separation;
            for (int32 I=0; I<ClashImpacts.Num(); I+=2)
            {
                ClashImpacts[I]->SetWorldLocation(End-PlayerOffset);
                ClashImpacts[I+1]->SetWorldLocation(End+LichOffset);
            }
            if (Age>=NextClashImpact)
            {
                for (int32 Side=0; Side<2; ++Side)
                {
                    auto* Burst=ClashImpacts[NextClashSlot+Side].Get();
                    const float BaseScale=FMath::Lerp(.22f,.62f,Strength);
                    const float TipRadius=PlayerContactCap->GetComponentScale().X;
                    constexpr float PlayerFireRadiusAtUnitScale=105.f;
                    const float BurstScale=Side==0 ? FMath::Max(BaseScale*1.18f,TipRadius/PlayerFireRadiusAtUnitScale) : BaseScale;
                    Burst->SetWorldScale3D(FVector(BurstScale));
                    Burst->Activate(true);
                }
                NextClashSlot=(NextClashSlot+2)%ClashImpacts.Num();
                NextClashImpact=Age+FMath::Lerp(.25f,.19f,Strength);
                UE_LOG(LogTemp,Verbose,TEXT("Counterbeam parry burst age=%.2f taps=%d"),Age,int32(ClashTaps));
            }
        }
        const FQuat Basis=FRotationMatrix::MakeFromZ(Axis.GetSafeNormal()).ToQuat();
        RenderImpactBursts(End,Basis,Age);
        if (!bWallBurstPlayed && CounterAge()>=BeamImpactTime+.46f && !CounterWallNormal.IsNearlyZero())
        {
            bWallBurstPlayed=true;
            const FVector Face=End+FVector(CounterWallNormal)*36.f;
            ContactVolume->SetWorldTransform(FTransform(FQuat::Identity,Face,FVector(5.2f)));
            ContactBurst->SetWorldLocationAndRotation(Face,FRotationMatrix::MakeFromZ(CounterWallNormal).ToQuat());
            ContactBurst->SetWorldScale3D(FVector(2.4f));
            ContactBurst->Activate(true);
            ContactBurst->AdvanceSimulation(3,1.f/30.f);
        }
        ClashFlash->SetWorldLocation(End);
        ClashFlash->SetWorldRotation(Basis);
        if (!Cast<UMaterialInstanceDynamic>(ClashFlash->GetMaterial(0)))
            if (auto* Mat = ClashFlash->CreateDynamicMaterialInstance(0))
                Mat->SetVectorParameterValue(TEXT("Color"), FLinearColor(.64f,.80f,.92f));
        const float FaceScale = PlayerContactCap->GetComponentScale().X * .018f;
        ClashFlash->SetWorldScale3D(FVector(FaceScale, FaceScale, FMath::Max(.012f, FaceScale*.065f)));
        ClashFlash->SetVisibility(bContactFire);
    }
    const FVector Direction = (End - Start).GetSafeNormal();
    const float Progress = FMath::Clamp((Age - RainSeconds + Warn) / Warn, 0.f, 1.f);
    const float ShotAge = FMath::Max(0.f, Age - RainSeconds);
    const float Distance = FVector::Distance(Start, End);
    if (Firing && !bLastStand && !bGroundImpactPlayed && !GroundHitNormal.IsNearlyZero() &&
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
    if (Firing && !bLastStand && bGroundImpactPlayed && ShotAge >= NextContactPulse)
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
    const bool bShowVolume = !bDuelling && bGroundImpactPlayed && VolumeStrength > .001f;
    ContactMotes->SetVisibility(bShowVolume);
    if (bShowVolume) UpdateImpactMotes(*ContactMotes,ShotAge-ContactStartAge,VolumeStrength);
    const bool bWallPlume=bClashing && bWallBurstPlayed;
    ContactVolume->SetVisibility(bShowVolume || bWallPlume);
    FailedShotSmoke->SetVisibility(bFailureSmoke);
    if (bFailureSmoke)
    {
        const float AgeSinceHit = FailureAge - PierceTime;
        const float T = AgeSinceHit / (SmokeEnd - PierceTime);
        const float Spread = 1.f - FMath::Exp(-4.8f * AgeSinceHit);
        const float Lift = FMath::SmoothStep(.13f, 1.9f, AgeSinceHit);
        const float Width = 72.f + 206.f * Spread + 62.f * T;
        const float Height = 42.f + 56.f * Spread + 136.f * Lift;
        const FVector Radii(Width, Width, Height);
        const FVector Center = FVector(FailedShotHit) + FVector(FailedHitNormal) * 8.f
            + FVector::UpVector * (Height * .42f + 96.f * T * T);
        FailedShotSmoke->SetWorldTransform(FTransform(FQuat::Identity, Center, Radii / 50.f));
        if (!FailedSmokeMID) FailedSmokeMID = FailedShotSmoke->CreateDynamicMaterialInstance(0);
        if (FailedSmokeMID)
        {
            FailedSmokeMID->SetVectorParameterValue(TEXT("SmokeRadii"), FLinearColor(Radii));
            FailedSmokeMID->SetScalarParameterValue(TEXT("PulseAge"), AgeSinceHit);
            FailedSmokeMID->SetScalarParameterValue(TEXT("Strength"), 1.35f * (1.f - FMath::SmoothStep(.42f, 1.f, T)));
        }
    }
    if (bWallPlume)
    {
        const float ImpactAge=CounterAge()-BeamImpactTime-.45f;
        ContactVolume->SetScalarParameterValueOnMaterials(TEXT("Strength"),1.f);
        ContactVolume->SetScalarParameterValueOnMaterials(TEXT("PulseAge"),FMath::Max(0.f,ImpactAge));
        ClashRings->SetVisibility(true);
        if (ClashRings->GetInstanceCount()>0)
        {
            const float T=FMath::Clamp(ImpactAge/.48f,0.f,1.f);
            const float Size=FMath::Lerp(.4f,6.2f,1.f-FMath::Square(1.f-T));
            ClashRings->SetCustomDataValue(0,0,1.f-FMath::SmoothStep(.36f,1.f,T),false);
            ClashRings->UpdateInstanceTransform(0,FTransform(FRotationMatrix::MakeFromZ(CounterWallNormal).ToQuat(),
                End+FVector(CounterWallNormal)*42.f,FVector(Size,Size,1.f)),true,true,true);
        }
    }
    if (bShowVolume)
    {
        ContactVolume->SetScalarParameterValueOnMaterials(TEXT("Strength"),VolumeStrength);
        ContactVolume->SetScalarParameterValueOnMaterials(TEXT("PulseAge"),FMath::Max(0.f, ShotAge - NextContactPulse + ContactPulseInterval));
    }
    const float Radius = FMath::Lerp(5.f, 47.f * (bLastStand ? LastStandBeamScale : 1.f), Progress) +
        (Firing ? 2.f * FMath::Exp(-ShotAge * 12.f) : 0.f);
    const bool bShell = Telegraph || (Firing && ShotAge < ShellLifetime);
    Charge->SetVisibility(bShell);
    const float AxialRadius = Radius * .91f;
    const float Gap = bLastStand && Telegraph ? 48.f*FMath::Sin(PI*Progress) : 0.f;
    // Leave a short runway between the scythe spike and the rear surface of the charge.
    constexpr float ScytheSealSpacing = 12.f;
    const float ChargeClearance = bLastStand ? 4.f * ScytheSealSpacing + Gap : 1.f;
    const FVector ChargeCenter = Start + Direction * (AxialRadius + ChargeClearance);
    const bool bShowSeals = !Direction.IsNearlyZero() && (Telegraph || (Beat == ELichRainBeat::Fire && (!bLastStand || ShotAge < .70f)));
    CastingSeals->SetVisibility(bShowSeals);
    if (bShowSeals)
    {
        const auto* CombatAI = GetOwner() ? GetOwner()->FindComponentByClass<UWHLichCombatAI>() : nullptr;
        const int32 SealCount = bLastStand || (CombatAI && CombatAI->IsTransformedReaper()) ? 3 : 1;
        CastingSeals->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Direction).ToQuat(), Start));
        for (int32 Layer = 0; Layer < SealCount; ++Layer)
        {
            const float Open = Firing ? (bLastStand ? 1.f-FMath::SmoothStep(.44f,.70f,ShotAge) : 1.f) : FMath::SmoothStep(.19f*Layer, .60f+.19f*Layer, Progress);
            const float RingRadius = (Layer == 0 ? 84.f : 84.f + 30.f*Layer) * (bLastStand ? LastStandBeamScale : 1.f);
            const float Spin = Age * (Layer % 2 ? -.36f : .26f);
            const float AlongBeam = bLastStand ? (Layer + 1) * ScytheSealSpacing : 24.f + Layer*49.f;
            const FTransform Plane(FQuat(FVector::UpVector, Spin), FVector(0,0,AlongBeam));
            WHLichCastingSeal::Draw(*CastingSeals, Layer, Plane, RingRadius, Open);
        }
    }
    ChargeSpiral->SetVisibility(bLastStand && Telegraph);
    if (bShell)
    {
        Charge->SetWorldLocationAndRotation(ChargeCenter, FRotationMatrix::MakeFromZ(Direction).ToQuat());
        Charge->SetScalarParameterValueOnMaterials(TEXT("BeamFiring"), Firing ? FMath::Clamp(ShotAge / ShellLifetime, .001f, 1.f) : 0.f);
        Charge->SetWorldScale3D(FVector(Radius, Radius, AxialRadius) * .02f);
        Charge->SetScalarParameterValueOnMaterials(TEXT("Ignition"),
            Firing ? FMath::Exp(-ShotAge * 14.f) : 0.f);
        if (bLastStand && Telegraph) RenderChargeSpiral(Start, ChargeCenter, Direction, Progress);
    }
    if (Telegraph)
    {
        const FVector Flat(End.X-Start.X,End.Y-Start.Y,0);
        FVector Mid=Start+Flat*.5f;Mid.Z=GetActorLocation().Z+3;
        Line->SetWorldTransform(FTransform(Flat.Rotation(),Mid,FVector(Flat.Size()*.01f,(bLastStand ? StreamRadius*LastStandBeamScale : BeamWidth)*.02f,1)));
    }
    constexpr float BurstDuration = .27f;
    const bool bBurst = Firing && ShotAge < BurstDuration;
    MuzzleBurst->SetVisibility(bBurst);
    Core->SetVisibility(Firing && Recoil<.995f);
    JetMouth->SetVisibility(Firing && Recoil<.995f);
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
        const float Ripple=bClashing ? .032f*FMath::Sin(ShotAge*12.f) : .10f*FMath::Sin(ShotAge*38.f);
        const float Pressure = (1.f-Recoil)*(.33f + .67f * Open + Ripple*Open) * (bLastStand ? LastStandBeamScale : 1.f);
        // A round shaft intersects a sloped surface in an ellipse. Bury its far rim so
        // the opaque floor clips every part of the shaft before the cylinder end cap.
        const double Incidence = -FVector::DotProduct(Direction, GroundHitNormal);
        double VisualDistance = Distance;
        if (!bDuelling && Incidence > UE_SMALL_NUMBER)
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
        if (BeamMID)
        {
            BeamMID->SetScalarParameterValue(TEXT("DuelContactWidth"),bClashing ? StreamRadius*Pressure : 0.f);
            if (bClashing)
            {
                BeamMID->SetVectorParameterValue(TEXT("DuelContactWorld"),FLinearColor(End));
                BeamMID->SetVectorParameterValue(TEXT("DuelContactAxis"),FLinearColor(-Direction));
            }
        }
        const float LichDepth=bClashing ? FMath::Min(StreamRadius*Pressure*.12f, FMath::Max(0.f, Length-MouthLength)*.40f) : 0.f;
        if (bClashing)
        {
            if (LichContactCap->GetMaterial(0)!=Core->GetMaterial(0))
                LichContactCap->SetMaterial(0,Core->GetMaterial(0));
            // A cylinder end cap reads as a disc even when its colour is blended.
            // Draw the outside of the shaft only, and let the pixel fade end the stream.
            if (!LichContactCap->GetNumSections())
            {
                TArray<FVector> P,N;
                TArray<int32> Tri;
                TArray<FVector2D> UV;
                constexpr int32 Sides=48;
                constexpr int32 Rows=40;
                for (int32 Row=0;Row<=Rows;++Row)
                    for (int32 J=0;J<=Sides;++J)
                    {
                        const float U=float(J)/Sides;
                        const FVector Out(FMath::Cos(U*2*PI),FMath::Sin(U*2*PI),0);
                        const float Along=float(Row)/Rows;
                        const float Focus=BeamTipProfile(Along);
                        P.Add(Out*Focus+FVector::UpVector*Along); N.Add(Out); UV.Emplace(U,Along);
                        if (Row<Rows && J<Sides)
                        {
                            const int32 A=Row*(Sides+1)+J, B=A+Sides+1;
                            Tri.Append({A,B,A+1,A+1,B,B+1});
                        }
                    }
                LichContactCap->CreateMeshSection_LinearColor(0,P,Tri,N,UV,{},{},false);
            }
            const float CapRadius=StreamRadius*Pressure;
            LichContactCap->SetWorldTransform(FTransform(Orientation,Outlet+Direction*MouthLength,
                FVector(CapRadius,CapRadius,FMath::Max(0.f,Length-MouthLength))));

        }
        const float BodyLength = FMath::Max(0.f, Length - MouthLength - LichDepth);
        Core->SetVisibility(!bClashing && BodyLength > 1.f && Recoil<.995f);
        if (bLastStand)
        {
            if (!Cast<UMaterialInstanceDynamic>(DenseBeam->GetMaterial(0)))
                if (auto* Mat=DenseBeam->CreateDynamicMaterialInstance(0))
                    Mat->SetVectorParameterValue(TEXT("Color"),FLinearColor(.115f,.012f,.17f));
            const float Inner=StreamRadius*Pressure*(bClashing ? .0187f : .016f);
            DenseBeam->SetVisibility(BodyLength>2.f && Recoil<.995f);
            const float InnerLength=FMath::Max(0.f,BodyLength+LichDepth);
            DenseBeam->SetWorldTransform(FTransform(Orientation,Outlet+Direction*(MouthLength+InnerLength*.5f),
                FVector(Inner,Inner,InnerLength*.01f)));
        }
        const float Rad = StreamRadius * Pressure * .02f;
        Core->SetWorldTransform(FTransform(Orientation, Outlet + Direction * (MouthLength + BodyLength * .5f),
            FVector(Rad, Rad, BodyLength * .01f)));
        Beam->SetVisibility(Recoil<.85f);
        Beam->SetWorldLocationAndRotation(Opening,Direction.Rotation());
        Beam->SetWorldScale3D(FVector(.75f));
        Beam->SetVariableLinearColor(TEXT("Color"), bLastStand ? FLinearColor(.09f,.012f,.17f) : FLinearColor(.42f,.13f,1.2f));

        if(!bPlayedBeam){Beam->Activate(true);bPlayedBeam=true;}
    }
    else if(bPlayedBeam){Beam->DeactivateImmediate();bPlayedBeam=false;}
}
void AWHLichRainFinale::UpdatePalmPose(float Age)
{
    if (!PalmReach || !GetOwner()) return;
    const auto* Combat = GetOwner()->FindComponentByClass<UWHLichCombatAI>();
    if (!Combat || !Combat->IsTransformedReaper()) return;
    if (Beat == ELichRainBeat::Recover || Beat == ELichRainBeat::WaitingForTarget) { ReturnFromPalmPose(); return; }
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

void AWHLichRainFinale::RenderChargeSpiral(FVector Tip, FVector Center, FVector Axis, float Progress)
{
    constexpr int32 TipStrands = 3, InflowStrands = 7, Links = 22;
    const double Radius = Charge->GetComponentScale().X * 50.;
    const double AxialRadius = Charge->GetComponentScale().Z * 50.;
    FVector U,V;
    Axis.FindBestAxisVectors(U,V);
    FRandomStream Random(StormSeed);
    for (int32 Strand=0; Strand<TipStrands+InflowStrands; ++Strand)
    {
        const bool Outer = Strand >= TipStrands;
        const float Phase = Outer ? (Strand-TipStrands+Random.FRandRange(-.22f,.22f))/InflowStrands
                                  : float(Strand)/TipStrands;
        const float Azimuth = Phase*2.f*PI;
        const FVector Radial = U*FMath::Cos(Azimuth) + V*FMath::Sin(Azimuth);
        const FVector Normal = Outer ? (Radial+Axis*Random.FRandRange(-.6f,.4f)).GetSafeNormal() : -Axis;
        // Support point of the scaled charge sphere. The whole curve stays outside this tangent plane.
        const FVector Axial = Axis*(Axis|Normal);
        const FVector Weighted = Radius*Radius*(Normal-Axial) + AxialRadius*AxialRadius*Axial;
        const FVector Contact = Center + Weighted / FMath::Sqrt(Weighted|Normal);
        FVector Across, Around;
        Normal.FindBestAxisVectors(Across,Around);
        const float Length = Outer ? Random.FRandRange(52.f,115.f) : FVector::Dist(Tip,Contact);
        const float Cycle = FMath::Frac(Progress*(1.4f+.33f*Phase)+Phase);
        // Outside wisps travel in short packets with a head and a tail, then disappear on contact.
        const float Head = Outer ? FMath::Min(1.f,Cycle*1.55f) : 1.f;
        const float Tail = Outer ? FMath::Clamp(Cycle*1.55f-.55f,0.f,1.f) : 0.f;
        FVector Previous;
        for (int32 J=0; J<=Links; ++J)
        {
            const float Along = float(J)/Links;
            const float T = FMath::Lerp(Tail,Head,Along);
            const float Angle = 2.f*PI*(Phase + (.55f+.25f*Phase)*T - 1.15f*Progress)
                + .38f*FMath::Sin(9.f*T+Azimuth);
            const float Spread = Outer ? (1.f-T)*(30.f+16.f*FMath::Sin(PI*T))
                : FMath::Min(Length*.6f,33.f)*FMath::Sin(PI*T)*(1.f-.45f*T);
            const FVector Point = Contact + Normal*(Length*(1.f-T)) +
                Spread*(Across*FMath::Cos(Angle) + Around*FMath::Sin(Angle));
            if (J>0)
            {
                const FVector Delta = Point-Previous;
                const float Width = (Outer ? .028f : .035f)*FMath::Sin(PI*(J-.5f)/Links)*
                    FMath::SmoothStep(0.f,.22f,1.f-T+.5f*(Head-Tail)/Links)*
                    FMath::SmoothStep(0.f,4.f,Length*(Head-Tail));
                const FTransform Segment(Delta.IsNearlyZero() ? FQuat::Identity : FRotationMatrix::MakeFromZ(Delta).ToQuat(),
                    (Previous+Point)*.5, FVector(Width,Width,Delta.Size()*.01));
                const int32 Index = Strand*Links+J-1;
                if (Index>=ChargeSpiral->GetInstanceCount()) ChargeSpiral->AddInstance(Segment,true);
                else ChargeSpiral->UpdateInstanceTransform(Index,Segment,true,false,true);
                ChargeSpiral->SetCustomDataValue(Index,0,.4f+.6f*T,false);
            }
            Previous=Point;
        }
    }
    ChargeSpiral->MarkRenderStateDirty();
}

float AWHLichRainFinale::DefeatDownTime()
{
    if (CachedDownTime >= 0.f || !DefeatFall) return FMath::Max(0.f, CachedDownTime);
    const float Length = DefeatFall->GetPlayLength();
    CachedDownTime = Length * .45f;
    const USkeleton* Skeleton = DefeatFall->GetSkeleton();
    if (!Skeleton) return CachedDownTime;
    // The lying pose is where the hips sit lowest in component space.
    const FReferenceSkeleton& Ref = Skeleton->GetReferenceSkeleton();
    int32 Hips = INDEX_NONE;
    for (const TCHAR* Name : {TEXT("pelvis"), TEXT("J_Bip_C_Hips"), TEXT("hips"), TEXT("Hips")})
        if ((Hips = Ref.FindBoneIndex(FName(Name))) != INDEX_NONE) break;
    if (Hips == INDEX_NONE) return CachedDownTime;
    TArray<int32, TInlineAllocator<8>> Chain;
    for (int32 Bone = Hips; Bone != INDEX_NONE; Bone = Ref.GetParentIndex(Bone)) Chain.Add(Bone);
    constexpr int32 Samples = 60;
    float Lowest = MAX_flt;
    for (int32 Sample = 0; Sample <= Samples; ++Sample)
    {
        const double Time = double(Length) * Sample / Samples;
        FTransform Component = FTransform::Identity;
        for (int32 Index = Chain.Num() - 1; Index >= 0; --Index)
        {
            FTransform Local;
            DefeatFall->GetBoneTransform(Local, FSkeletonPoseBoneIndex(Chain[Index]), FAnimExtractContext(Time), false);
            Component = Local * Component;
        }
        if (Component.GetLocation().Z < Lowest)
        {
            Lowest = Component.GetLocation().Z;
            CachedDownTime = float(Time);
        }
    }
    UE_LOG(LogTemp, Verbose, TEXT("Lich duel defeat fall: %.2fs of %.2fs is the lying pose"), CachedDownTime, Length);
    return CachedDownTime;
}

float AWHLichRainFinale::DefeatTotalSeconds() const
{
    return (DefeatFall ? DefeatFall->GetPlayLength() : 1.f) + DefeatHoldSeconds + (DefeatGetUp ? DefeatGetUp->GetPlayLength() : 0.f);
}

float AWHLichRainFinale::DefeatFlightSeconds() const
{
    const float Distance = FVector::Dist2D(FVector(DefeatStart), FVector(DefeatLanding));
    return FMath::Clamp(Distance / 1600.f, .25f, .55f);
}

bool AWHLichRainFinale::IsDefeatKnockdown(float Age) const
{
    const float Since = Age - FailedShotAge;
    return FailedShotAge > -50.f && Since >= 0.f && Since < DefeatTotalSeconds();
}

FVector AWHLichRainFinale::FindDefeatLanding(const ACharacter& Victim, const FVector& Axis) const
{
    const FVector Start = Victim.GetActorLocation();
    const FVector Forward = Axis.GetSafeNormal2D();
    const float Radius = Victim.GetCapsuleComponent()->GetScaledCapsuleRadius();
    const FVector Normal = FVector(FailedHitNormal).GetSafeNormal2D();
    FVector Goal;
    if (FailedHitNormal.IsNearlyZero())
        Goal = Start + Forward * FMath::Min(1200.f, float(FVector::Dist2D(Start, FVector(FailedShotHit))));
    else if (FMath::Abs(FailedHitNormal.Z) > .7f)
        Goal = FVector(FailedShotHit); // the beam struck the floor
    else
        Goal = FVector(FailedShotHit) + Normal * (Radius + 30.f);
    // Stay inside the encounter footprint and never move toward the lich.
    const FTransform Frame = GetActorTransform();
    FVector Local = Frame.InverseTransformPositionNoScale(Goal);
    const float Margin = Radius + 60.f;
    Local.X = FMath::Clamp(Local.X, -FMath::Max(0.f, Extent.X - Margin), FMath::Max(0.f, Extent.X - Margin));
    Local.Y = FMath::Clamp(Local.Y, -FMath::Max(0.f, Extent.Y - Margin), FMath::Max(0.f, Extent.Y - Margin));
    Goal = Frame.TransformPositionNoScale(Local);
    if (FVector::DotProduct(Goal - Start, Forward) < 0.f) Goal = Start;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(LichDefeatLanding), false, this);
    Query.AddIgnoredActor(GetOwner());
    Query.AddIgnoredActor(&Victim);
    FHitResult Ground;
    const float HalfHeight = Victim.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    Goal.Z = GetWorld()->LineTraceSingleByChannel(Ground, FVector(Goal.X, Goal.Y, Start.Z + 300.f),
        FVector(Goal.X, Goal.Y, Start.Z - 2000.f), ECC_Visibility, Query)
        ? Ground.ImpactPoint.Z + HalfHeight + 2.f : Start.Z;
    return Goal;
}

void AWHLichRainFinale::ReleaseDefeatProtection()
{
    if (DefeatProtectedASC.IsValid())
        DefeatProtectedASC->RemoveLooseGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Buff.Invulnerable")),1,EGameplayTagReplicationState::TagAndCountToAll);
    DefeatProtectedASC.Reset();
}

void AWHLichRainFinale::UpdateDefeatKnockdown(float Age)
{
    ACharacter* Victim = DefeatVictim;
    if (!IsDefeatKnockdown(Age) || !IsValid(Victim) || !DefeatFall)
    {
        StopDefeatKnockdown();
        // Release together with the defeat camera, when the loser can move again.
        const bool bStillLocked = IsValid(Victim) && FailedShotAge > -50.f && Age - FailedShotAge < DefeatTotalSeconds() + DefeatViewTail;
        if (HasAuthority() && !bStillLocked) ReleaseDefeatProtection();
        return;
    }
    if (KnockdownShotAge != FailedShotAge)
    {
        KnockdownShotAge = FailedShotAge;
        bKnockdownLanded = false;
    }
    const float Since = Age - FailedShotAge;
    // The server owns the position; the owning client mirrors it so its own view stays smooth.
    if (!bKnockdownLanded && (HasAuthority() || Victim->IsLocallyControlled()))
    {
        const float Flight = FMath::Clamp(Since / DefeatFlightSeconds(), 0.f, 1.f);
        Victim->SetActorLocation(FMath::Lerp(FVector(DefeatStart), FVector(DefeatLanding), 1.f - FMath::Square(1.f - Flight)));
        bKnockdownLanded = Flight >= 1.f;
    }
    auto* Mesh = Victim->GetMesh();
    auto* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
    // Fall (with the hold on the lying pose), then the get-up, which starts on the fall's last frame.
    const float GetUpAt = DefeatFall->GetPlayLength() + DefeatHoldSeconds;
    const bool bGettingUp = DefeatGetUp && Since >= GetUpAt;
    UAnimSequence* Clip = bGettingUp ? DefeatGetUp.Get() : DefeatFall.Get();
    if (!Anim || !Mesh->GetSkeletalMeshAsset() || Clip->GetSkeleton() != Mesh->GetSkeletalMeshAsset()->GetSkeleton()) return;
    if (Anim != FallAnimator || !ActiveFallMontage || !Anim->Montage_IsActive(ActiveFallMontage) || ActiveFallMontage->GetFirstAnimReference() != Clip)
    {
        // Switching fall -> get-up on the same animator: Montage_Play cross-fades the two identical poses.
        if (Anim != FallAnimator) StopDefeatKnockdown();
        auto* Montage = UAnimMontage::CreateSlotAnimationAsDynamicMontage(Clip, TEXT("DefaultSlot"), .08f, .30f, 1.f, 1);
        if (!Montage) return;
        Montage->bEnableAutoBlendOut = false;
        if (Anim->Montage_Play(Montage, 1.f) <= 0.f) return;
        // Driven by the shared clock below, like the duel push.
        Anim->Montage_SetPlayRate(Montage, 0.f);
        ActiveFallMontage = Montage;
        FallAnimator = Anim;
    }
    if (bGettingUp)
    {
        Anim->Montage_SetPosition(ActiveFallMontage, FMath::Min(Since - GetUpAt, DefeatGetUp->GetPlayLength() - .001f));
        return;
    }
    // Play to the lying pose, hold it, then finish the fall.
    const float Down = DefeatDownTime();
    const float AnimTime = Since < Down ? Since : (Since < Down + DefeatHoldSeconds ? Down : Since - DefeatHoldSeconds);
    Anim->Montage_SetPosition(ActiveFallMontage, FMath::Min(AnimTime, DefeatFall->GetPlayLength() - .001f));
}

void AWHLichRainFinale::StopDefeatKnockdown()
{
    if (auto* Anim = FallAnimator.Get(); Anim && ActiveFallMontage && Anim->Montage_IsActive(ActiveFallMontage))
        Anim->Montage_Stop(.30f, ActiveFallMontage);
    ActiveFallMontage = nullptr;
    FallAnimator.Reset();
}

void AWHLichRainFinale::StopDuelPose()
{
    if (auto* Anim=DuelAnimator.Get(); Anim && ActiveDuelMontage && Anim->Montage_IsActive(ActiveDuelMontage))
        Anim->Montage_Stop(.50f,ActiveDuelMontage);
    ActiveDuelMontage=nullptr;
    DuelAnimator.Reset();
    if (auto* Mesh=GroundedMesh.Get())
    {
        FVector Relative=Mesh->GetRelativeLocation();
        Relative.Z=GroundBaseZ;
        Mesh->SetRelativeLocation(Relative);
    }
    GroundedMesh.Reset();
}

void AWHLichRainFinale::UpdateDuelPose()
{
    auto* Mesh=IsValid(DuelPoseTarget) ? DuelPoseTarget->GetMesh() : nullptr;
    auto* Anim=Mesh ? Mesh->GetAnimInstance() : nullptr;
    UAnimSequence* Clip = nullptr;
    const float ShotAge = DuelShotAge();
    if (!bResolveHeard && bCounterWon && ResolveVoice && IsValid(DuelPoseTarget))
    {
        const float Offset = CounterAge();
        if (Offset < ResolveVoice->Duration) PlayDuelVoice(ResolveVoice, 1.25f, Offset);
        bResolveHeard = true;
    }
    constexpr float FollowMidpoint = (BeamFollowStart + BeamImpactTime) * .5f;
    const bool bCameraPassedPlayer = bCounterWon && CounterAge() >= FollowMidpoint;
    // Never restart the duel pose over the defeat fall.
    const auto* GS = GetWorld()->GetGameState();
    const bool bKnockedDown = GS && IsDefeatKnockdown(float(GS->GetServerWorldTimeSeconds() - StartTime));
    if (Beat == ELichRainBeat::Fire && ShotAge >= HandLiftStart && !bCameraPassedPlayer && !bKnockedDown)
    {
        Clip = ShotAge < BeamArrival ? DuelRaise.Get() : DuelBrace.Get();
        if (StepShotAge >= 0.f) Clip = DuelPush.Get();
    }
    if (!Anim || !Clip || !Mesh->GetSkeletalMeshAsset() || Clip->GetSkeleton()!=Mesh->GetSkeletalMeshAsset()->GetSkeleton())
    {
        StopDuelPose();
        return;
    }
    if (Anim==DuelAnimator && ActiveDuelMontage && Anim->Montage_IsActive(ActiveDuelMontage) && ActiveDuelMontage->GetFirstAnimReference()==Clip)
    {
        if (Clip==DuelPush)
        {
            const float Clock = DuelStrideClock(ShotAge);
            // The montage segment ends at an exclusive boundary. Sample inside it to hold the extended palm.
            const float LastPoseTime = FMath::Max(0.f, Clip->GetPlayLength() - .001f);
            Anim->Montage_SetPosition(ActiveDuelMontage, FMath::Min(LastPoseTime, Clip->GetPlayLength() * (Clock / 3.f)));
            PlayGroundedDuelStep(Clock);
        }
        return;
    }
    if (Anim!=DuelAnimator) StopDuelPose();
    DuelAnimator=Anim;
    const float Rate=Clip==DuelRaise ? Clip->GetPlayLength()/(BeamArrival-HandLiftStart) : 1.f;
    const float BlendIn = Clip == DuelBrace ? BraceEnd - BeamArrival : (Clip == DuelPush ? .34f : .22f);
    UAnimMontage* Montage = UAnimMontage::CreateSlotAnimationAsDynamicMontage(
        Clip, TEXT("DefaultSlot"), BlendIn, .50f, 1.f, Clip == DuelBrace ? 32 : 1);
    if (Montage)
    {
        // Each pose hands off to the next beat. Release the final pose once the beam camera has traveled halfway.
        Montage->bEnableAutoBlendOut = false;
        ActiveDuelMontage = Anim->Montage_Play(Montage, Rate) > 0.f ? Montage : nullptr;
        if (ActiveDuelMontage && Clip==DuelPush)
            Anim->Montage_SetPlayRate(ActiveDuelMontage, 0.f);
    }
}

void AWHLichRainFinale::UpdateLastStandMusic()
{
    auto* Music = GetGameInstance()->GetSubsystem<UWHMusicSubsystem>();
    if (!Music || bScoreWon) return;

    const float ShotAge = DuelShotAge();
    const bool bFiring = Beat == ELichRainBeat::Fire && ShotAge >= 0.f;
    // Leave the regional combat loop running through the rain and any wait for line of sight.
    if (!bFiring)
    {
        if (bPlayingChoir)
        {
            if (IsValid(Score)) Score->FadeOut(.5f, 0.f);
            Score = nullptr;
            bPlayingChoir = false;
            Music->SetDuelMusicGain(1.f, .5f);
        }
        return;
    }
    if (!bPlayingChoir && MusicChoir && ShotAge < MusicChoir->Duration)
    {
        Score = UGameplayStatics::CreateSound2D(this, MusicChoir);
        if (!Score) return;
        const float Fade = FMath::Clamp(BeamArrival - ShotAge, .04f, .72f);
        Score->FadeIn(Fade, .78f, ShotAge);
        Music->SetDuelMusicGain(0.f, Fade);
        bPlayingChoir = true;
        bPalmDucked = false;
    }
    if (!bPlayingChoir || !IsValid(Score)) return;
    if (bCounterWon || ClashTaps >= AWHLichBeamDuel::Required)
    {
        bScoreWon = true;
        Score->AdjustVolume(.8f, 1.f);
        Music->FinishBossScore(Score);
        return;
    }
    const bool bDuck = ShotAge >= BraceEnd - .12f && ShotAge < BraceEnd + .24f;
    if (bDuck != bPalmDucked)
    {
        bPalmDucked = bDuck;
        Score->AdjustVolume(bDuck ? .09f : .45f, bDuck ? .42f : .78f);
    }
}

void AWHLichRainFinale::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const auto* GS=GetWorld()->GetGameState();
    if(StartTime<0 || !GS) return;
    if (bLastStand && GetNetMode() != NM_DedicatedServer) UpdateLastStandMusic();
    if (VictoryDissolveStart >= 0.f)
    {
        if (GetNetMode()!=NM_DedicatedServer)
            RenderVictoryDissolve(GS->GetServerWorldTimeSeconds()-VictoryDissolveStart);
        return;
    }
    const float Age=GS->GetServerWorldTimeSeconds()-StartTime;
    if (HasAuthority() && bOpeningBlinkPending)
    {
        auto* Boss = Cast<AWHMonsterCharacterBase>(GetOwner());
        auto* AI = Boss ? Boss->FindComponentByClass<UWHLichCombatAI>() : nullptr;
        if (!AI || Boss->IsDead()) { Destroy(); return; }
        if (!bDepartureShown && Age >= -.3f)
        {
            AI->PlayCombatBlinkVeil(false);
            bDepartureShown = true;
        }
        if (Age >= 0.f)
        {
            const FVector Destination = GetActorLocation() + FVector::UpVector *
                (Boss->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + AI->PostVesselHoverHeight + LastStandExtraHeight);
            const FRotator Facing = Aim.IsValid() ? FRotator(0,(Aim->GetActorLocation()-Destination).Rotation().Yaw,0) : Boss->GetActorRotation();
            if (!Boss->TeleportTo(Destination,Facing) || !SpawnMarshHands()) { Destroy(); return; }
            Boss->GetCharacterMovement()->StopMovementImmediately();
            AI->PlayCombatBlinkVeil(true);
            Boss->ForceNetUpdate();
            bOpeningBlinkPending = false;
        }
    }
    if (Age < 0.f) return;
    if (bLastStand && Age < .65f && GetNetMode()!=NM_DedicatedServer)
    {
        for (auto It=GetWorld()->GetPlayerControllerIterator(); It; ++It)
        {
            APlayerController* PC=It->Get();
            if (!PC || !PC->IsLocalController() || !PC->GetPawn() || PC->GetViewTarget()!=PC->GetPawn()) continue;
            const FRotator Look=(GetActorLocation()-PC->GetPawn()->GetPawnViewLocation()).Rotation();
            PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), Look, DeltaSeconds, 8.f));
        }
    }
    UpdatePalmPose(Age);
    if(HasAuthority()) UpdateAuthority(Age);
    if(bLastStand && !IsActorBeingDestroyed()) UpdateDuelPose();
    if(bLastStand && !IsActorBeingDestroyed()) UpdateDefeatKnockdown(Age);
    if(VictoryDissolveStart < 0.f && !IsActorBeingDestroyed() && GetNetMode()!=NM_DedicatedServer) Render(Age);
}
void AWHLichRainFinale::RenderVictoryDissolve(float Elapsed)
{
    constexpr float Lifetime = 2.7f;
    const float Progress = FMath::Clamp(Elapsed / Lifetime, 0.f, 1.f);
    if (!bVictoryVisualsFrozen)
    {
        bVictoryVisualsFrozen = true;
        StopDuelPose();
        BeamAudio->FadeOut(.15f,0.f);
        BeamFlowAudio->FadeOut(.22f,0.f);
        if (DistantRumble.IsValid()) DistantRumble->FadeOut(.3f,0.f);
        TInlineComponentArray<UNiagaraComponent*> Systems(this);
        for (auto* System : Systems) System->Deactivate();

    }
    TInlineComponentArray<UMeshComponent*> Surfaces(this);
    for (auto* Surface : Surfaces)
    {
        if (Surface==VictoryMotes || !Surface->IsVisible()) continue;
        if (Progress>=1.f) { Surface->SetVisibility(false); continue; }
        // Engine debug solids have no erosion input. Only these use the remnant shell.
        if (VictoryRemnantMaterial && Surface->GetMaterial(0) && Surface->GetMaterial(0)->GetMaterial()->GetPathName().StartsWith(TEXT("/Engine/")))
            Surface->SetMaterial(0,VictoryRemnantMaterial);
        Surface->SetCustomPrimitiveDataFloat(27,Progress);
    }
    APlayerController* PC=GetWorld()->GetFirstLocalPlayerFromController() ?
        GetWorld()->GetFirstLocalPlayerFromController()->PlayerController : nullptr;
    if (!PC || !PC->PlayerCameraManager) return;
    int32 Width=0, Height=0;
    PC->GetViewportSize(Width,Height);
    if (Width<=0 || Height<=0) return;
    const FVector Eye=PC->PlayerCameraManager->GetCameraLocation();
    const FVector Forward=PC->PlayerCameraManager->GetCameraRotation().Vector();

    // Emit over the whiteout and recovery so the first cinematic view does not determine the whole field.
    constexpr int32 Budget=1250;
    constexpr float EmissionTime=3.f;
    const int32 TargetCount=FMath::Min(Budget,FMath::RoundToInt(70+Elapsed*(Budget-70)/EmissionTime));
    const int32 Attempts=Elapsed<EmissionTime ? FMath::Clamp(TargetCount-VictoryOrigins.Num(),0,76) : 0;
    for (int32 Attempt=0; Attempt<Attempts; ++Attempt)
    {
        FVector RayOrigin,Ray;
        const float X=VictoryRandom.FRandRange(.025f,.975f)*Width;
        const float Y=VictoryRandom.FRandRange(.12f,.98f)*Height;
        if (!PC->DeprojectScreenPositionToWorld(X,Y,RayOrigin,Ray)) continue;
        const FVector End=RayOrigin+Ray*VictoryRandom.FRandRange(240.f,1150.f);
        FHitResult Hit;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(LichVictoryMotes),false,this);
        Query.AddIgnoredActor(PC->GetPawn());
        FVector P=End;
        if (GetWorld()->LineTraceSingleByChannel(Hit,RayOrigin,End,ECC_Visibility,Query))
            P=Hit.ImpactPoint+Hit.ImpactNormal*6.f;
        if (FVector::DotProduct(P-Eye,Forward)<150.f) continue;
        VictoryOrigins.Add(P);
        VictoryBirthTimes.Add(Elapsed);
        const FTransform Initial(FQuat::Identity,P,FVector::ZeroVector);
        VictoryPoses.Add(Initial);
        VictoryMotes->AddInstance(Initial,true);
    }
    for (int32 I=0; I<VictoryOrigins.Num(); ++I)
    {
        const float Age=FMath::Max(0.f,Elapsed-VictoryBirthTimes[I]);
        const float T=FMath::Clamp(Age/(2.85f+.048f*(I%12)),0.f,1.f);
        const float HeightCm=(55.f+2.f*(I%15))*T;
        const float Phase=I*2.39996f;
        const float SwayX=11.f*(FMath::Sin(Phase+Age*1.8f)-FMath::Sin(Phase));
        const float SwayY=7.f*(FMath::Cos(Phase+Age*1.3f)-FMath::Cos(Phase));
        const FVector P=VictoryOrigins[I]+FVector(SwayX,SwayY,HeightCm);
        VictoryMotes->SetCustomDataValue(I,0,FMath::SmoothStep(.20f,.72f,T),false);
        const float Fade=FMath::SmoothStep(0.f,.12f,T)*(1.f-FMath::SmoothStep(.76f,1.f,T));
        const float Size=FVector::DotProduct(P-Eye,Forward)>0.f ? (.020f+.007f*(I%7))*Fade : 0.f;
        VictoryPoses[I]=FTransform(FQuat::Identity,P,FVector(Size));
    }
    if (!VictoryPoses.IsEmpty())
        VictoryMotes->BatchUpdateInstancesTransforms(0,VictoryPoses,true,true,true);
}

void AWHLichRainFinale::EndPlay(const EEndPlayReason::Type Reason)
{
    if (bPlayingChoir && !bScoreWon)
    {
        if (IsValid(Score)) Score->FadeOut(.45f, 0.f);
        if (GetGameInstance())
            if (auto* Music = GetGameInstance()->GetSubsystem<UWHMusicSubsystem>())
                Music->SetDuelMusicGain(1.f, .45f);
    }
    if (HasAuthority() && Reason == EEndPlayReason::Destroyed) ResolveCounterVictory();
    StopDuelPose();
    StopDefeatKnockdown();
    if (HasAuthority()) ReleaseDefeatProtection();
    if (bLastStand && DistantRumble.IsValid()) DistantRumble->FadeOut(.2f, 0.f);
    if (Reason == EEndPlayReason::Destroyed && (VictoryDissolveStart < 0.f || !HasAuthority())) ReturnFromPalmPose();
    BeamFlowAudio->Stop();
    BeamAudio->Stop();
    if (HasAuthority()) { EndDuel(); ReleaseBeamCurses(); }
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
    DOREPLIFETIME(AWHLichRainFinale,DuelPoseTarget);
    DOREPLIFETIME(AWHLichRainFinale,DefeatVictim);
    DOREPLIFETIME(AWHLichRainFinale,DefeatStart);
    DOREPLIFETIME(AWHLichRainFinale,DefeatLanding);
    DOREPLIFETIME(AWHLichRainFinale,bCounterWon);
    DOREPLIFETIME(AWHLichRainFinale,VictoryDissolveStart);
    DOREPLIFETIME(AWHLichRainFinale,StepShotAge);
    DOREPLIFETIME(AWHLichRainFinale,SecondStepAge);
    DOREPLIFETIME(AWHLichRainFinale,ThirdStepAge);
    DOREPLIFETIME(AWHLichRainFinale,WinShotAge);
    DOREPLIFETIME(AWHLichRainFinale,CounterWallNormal);
    DOREPLIFETIME(AWHLichRainFinale,ClashTaps);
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
    DOREPLIFETIME(AWHLichRainFinale,FailedShotAge);
    DOREPLIFETIME(AWHLichRainFinale,FailedShotHit);
    DOREPLIFETIME(AWHLichRainFinale,FailedHitNormal);
    DOREPLIFETIME(AWHLichRainFinale,GroundHitNormal);
    DOREPLIFETIME(AWHLichRainFinale,BeamEnd);
    DOREPLIFETIME(AWHLichRainFinale,FireOrigin);
}
