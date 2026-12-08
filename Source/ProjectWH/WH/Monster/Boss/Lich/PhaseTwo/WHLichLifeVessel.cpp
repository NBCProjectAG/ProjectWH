#include "WHLichLifeVessel.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/SceneComponent.h"
#include "GeometryCollection/GeometryCollectionActor.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "GeometryCollection/GeometryCollectionObject.h"
#include "Components/StaticMeshComponent.h"

AWHLichLifeVessel::AWHLichLifeVessel()
{
    // Keep the spawn origin at ground level and scale each mesh independently.
    USceneComponent* Ground = CreateDefaultSubobject<USceneComponent>(TEXT("Ground"));
    SetRootComponent(Ground);
    PropMesh->SetupAttachment(Ground);
    Crystal = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Crystal"));
    Crystal->SetupAttachment(Ground);
    Crystal->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Crystal->SetCollisionObjectType(ECC_Pawn);
    Crystal->ComponentTags.Add(TEXT("BreakableIntactOnly"));
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickInterval = 1.f/30.f;
    LifeCurrent = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("LifeCurrent"));
    LifeCurrent->SetupAttachment(Ground);
    LifeCurrent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    LifeCurrent->SetGenerateOverlapEvents(false);
    LifeCurrent->SetCanEverAffectNavigation(false);
    LifeCurrent->SetCastShadow(false);
    LifeCurrent->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Flow(TEXT("/Game/WH/Monster/VFX/Lich/LifeVessel/M_LichLifeCurrent"));
    LifeCurrent->SetMaterial(0, Flow.Object);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> RedFlow(TEXT("/Game/WH/Monster/VFX/Lich/LifeVessel/M_LichCrimsonCurrent"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> RedShard(TEXT("/Game/WH/Monster/VFX/Lich/LifeVessel/M_LichCrimsonShard"));
    CrimsonCurrent = RedFlow.Object;
    CrimsonShard = RedShard.Object;
    static ConstructorHelpers::FObjectFinder<UGeometryCollection> Shards(TEXT("/Game/WH/Monster/VFX/Lich/LifeVessel/GC_LichVesselGlass"));
    GlassFragments = Shards.Object;
}

void AWHLichLifeVessel::BeginPlay()
{
    if (bFinalRitualColors) MaxHealth = 200.f;
    Super::BeginPlay();
    PedestalRest = PropMesh->GetRelativeLocation();
    CrystalRest = Crystal->GetRelativeLocation();
    ApplyRitualColors();
    if (HasAuthority()) OnBroken.AddDynamic(this, &ThisClass::OnGlassBroken);
    SetActorTickEnabled(IsPedestalSinking() || (GetNetMode() != NM_DedicatedServer && !bBroken));
}

void AWHLichLifeVessel::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AWHLichLifeVessel, SinkStartTime);
    DOREPLIFETIME(AWHLichLifeVessel, EmergenceTime);
    DOREPLIFETIME_CONDITION(AWHLichLifeVessel, bFinalRitualColors, COND_InitialOnly);
}

void AWHLichLifeVessel::UseFinalRitualColors()
{
    bFinalRitualColors = true;
}

void AWHLichLifeVessel::ApplyRitualColors()
{
    if (GetNetMode() == NM_DedicatedServer) return;
    if (auto* Glow = Crystal->CreateDynamicMaterialInstance(0))
    {
        Glow->SetVectorParameterValue(TEXT("SparkleColor"), bFinalRitualColors
            ? FLinearColor(4.6f, .035f, .075f) : FLinearColor(.23f, 4.2f, .52f));
        Glow->SetScalarParameterValue(TEXT("CoreGlow"), 3.f);
    }
    if (bFinalRitualColors) LifeCurrent->SetMaterial(0, CrimsonCurrent);
}

void AWHLichLifeVessel::BeginEmergence()
{
    EmergenceTime = GetWorld()->GetTimeSeconds();
    const FVector Offset = FVector::DownVector * 175.;
    PropMesh->SetRelativeLocation(PedestalRest + Offset);
    Crystal->SetRelativeLocation(CrystalRest + Offset);
    SetActorTickEnabled(true);
    ForceNetUpdate();
}

void AWHLichLifeVessel::BeginPedestalSink()
{
    if (!HasAuthority() || IsPedestalSinking()) return;
    SinkStartTime = GetWorld()->GetTimeSeconds();
    OnRep_SinkStartTime();
    ForceNetUpdate();
}

void AWHLichLifeVessel::OnRep_SinkStartTime()
{
    PedestalStart = PropMesh->GetComponentLocation();
    if (!bBroken)
    {
        CrystalRest = Crystal->GetRelativeLocation();
        Crystal->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        bCurrentReleased = true;
    }
    SinkDistance = FMath::Max(0., PropMesh->Bounds.Origin.Z + PropMesh->Bounds.BoxExtent.Z - GetActorLocation().Z) + 5.;
    PropMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if (!bBroken)
        SinkDistance = FMath::Max(SinkDistance, Crystal->Bounds.Origin.Z + Crystal->Bounds.BoxExtent.Z - GetActorLocation().Z + 5.);
    SetActorTickEnabled(true);
}

void AWHLichLifeVessel::OnGlassBroken(AWHBreakableProp* Prop)
{
    if (!IsPedestalSinking()) ShowGlassFracture();
}

void AWHLichLifeVessel::ShowGlassFracture_Implementation()
{
    Crystal->SetVisibility(false);
    Crystal->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    bCurrentReleased = true;
    if (!GlassFragments || GetNetMode() == NM_DedicatedServer) return;

    const FTransform Transform = Crystal->GetComponentTransform();
    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.bDeferConstruction = true;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Debris = GetWorld()->SpawnActor<AGeometryCollectionActor>(AGeometryCollectionActor::StaticClass(), Transform, Params);
    if (!Debris) return;
    Debris->SetReplicates(false);
    auto* Pieces = Debris->GetGeometryCollectionComponent();
    Pieces->SetRestCollection(GlassFragments, true);
    if (bFinalRitualColors && CrimsonShard)
    {
        for (int32 Slot = 0; Slot < Pieces->GetNumMaterials(); ++Slot)
            Pieces->SetMaterial(Slot, CrimsonShard);
    }
    Pieces->EnableClustering = false;
    Pieces->SetCollisionObjectType(ECC_PhysicsBody);
    Pieces->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
    Pieces->SetCollisionResponseToAllChannels(ECR_Ignore);
    Pieces->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
    Pieces->SetCanEverAffectNavigation(false);
    Pieces->SetEnableDamageFromCollision(false);
    Debris->FinishSpawning(Transform);
    Pieces->SetSimulatePhysics(true);
    Pieces->ResetState();
    const FVector Center = Crystal->Bounds.Origin;
    Pieces->AddRadialImpulse(Center - FVector::UpVector * 7., 75.f, 170.f, RIF_Constant, true);
    Debris->SetLifeSpan(2.5f);
}

void AWHLichLifeVessel::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (EmergenceTime >= 0. && !IsPedestalSinking())
    {
        const auto* State = GetWorld()->GetGameState();
        const double Now = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
        const double T = FMath::Clamp((Now - EmergenceTime) / .65, 0., 1.);
        const FVector Offset = FVector::DownVector * (175. * (1. - FMath::SmoothStep(0., 1., T)));
        PropMesh->SetRelativeLocation(PedestalRest + Offset);
        Crystal->SetRelativeLocation(CrystalRest + Offset);
        if (T >= 1.) EmergenceTime = -1.;
    }
    if (IsPedestalSinking())
    {
        if (PropMesh->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
            PropMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        const auto* State = GetWorld()->GetGameState();
        const double Now = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
        const double Progress = FMath::Clamp((Now - SinkStartTime) / 1.2, 0., 1.);
        PropMesh->SetWorldLocation(PedestalStart - FVector::UpVector * SinkDistance * FMath::SmoothStep(0., 1., Progress));
        if (!bBroken) Crystal->SetRelativeLocation(CrystalRest + FVector::DownVector * SinkDistance * FMath::SmoothStep(0., 1., Progress));
        if (Progress >= 1.)
        {
            PropMesh->SetVisibility(false);
            LifeCurrent->SetVisibility(false);
            SetActorTickEnabled(false);
            if (HasAuthority()) Destroy();
            return;
        }
        if (GetNetMode() == NM_DedicatedServer) return;
    }
    auto* Boss = Cast<AWHMonsterCharacterBase>(GetOwner());
    constexpr float ReleaseDuration = .75f;
    bCurrentReleased |= bBroken;
    if (bCurrentReleased) ReleaseElapsed += DeltaTime;
    if (!Boss || Boss->IsDead() || (bCurrentReleased &&
        (ReleaseElapsed >= ReleaseDuration || LifeCurrent->GetNumSections() == 0)))
    {
        LifeCurrent->SetVisibility(false);
        if (!IsPedestalSinking() && (bCurrentReleased || (Boss && Boss->IsDead()))) SetActorTickEnabled(false);
        return;
    }

    // The ribbon runs from the crystal centre all the way through the shield to the sternum.
    const FTransform WorldToLocal = LifeCurrent->GetComponentTransform();
    const FVector Start = WorldToLocal.InverseTransformPosition(Crystal->Bounds.Origin);
    const FVector End = WorldToLocal.InverseTransformPosition(Boss->GetMesh()->GetSocketLocation(TEXT("spine_03")));
    const FVector Axis = (End - Start).GetSafeNormal();
    const FVector Side = FVector::CrossProduct(Axis, FVector::UpVector).GetSafeNormal();
    const FVector Normal = FVector::CrossProduct(Axis, Side).GetSafeNormal();
    constexpr int32 Steps = 24;
    const bool First = LifeCurrent->GetNumSections() == 0;
    if (First)
    {
        Points.SetNumUninitialized((Steps+1)*4);
    }
    const float Time = GetWorld()->GetTimeSeconds();
    const float Phase = GetActorLocation().X*.013f + GetActorLocation().Y*.019f;
    const float Release = FMath::Clamp(ReleaseElapsed / ReleaseDuration, 0.f, 1.f);
    const float ReleasedTail = FMath::SmoothStep(0.f, 1.f, Release);
    TArray<FVector2D> UVs;
    TArray<int32> Indices;
    for (int32 I=0; I<=Steps; ++I)
    {
        const float T = FMath::Lerp(ReleasedTail, 1.f, float(I)/Steps);
        const float Arch = FMath::Sin(PI*T);
        const FVector Center = FMath::Lerp(Start,End,T) + Arch*(FVector::UpVector*42.f
            + Side*(16.f + 6.f*FMath::Sin(8.f*T - 2.f*Time + Phase)));
        const float Width = (7.f + 13.f*Arch)*(1.f - .72f*T*T) * (1.f - Release*Release);
        for (int32 Plane=0; Plane<2; ++Plane)
        {
            const int32 K=4*I+2*Plane;
            const FVector Half = (Plane==0 ? Side : Normal)*Width;
            Points[K]=Center-Half;
            Points[K+1]=Center+Half;
            if (First || bCurrentReleased)
            {
                UVs.Add(FVector2D(T,0)); UVs.Add(FVector2D(T,1));
                if (First && I<Steps) Indices.Append({K,K+4,K+1,K+1,K+4,K+5});
            }
        }
    }
    if (First)
        LifeCurrent->CreateMeshSection_LinearColor(0,Points,Indices,{},UVs,{},{},false);
    else
        LifeCurrent->UpdateMeshSection_LinearColor(0,Points,{},UVs,{},{});
    LifeCurrent->SetVisibility(true);
}

