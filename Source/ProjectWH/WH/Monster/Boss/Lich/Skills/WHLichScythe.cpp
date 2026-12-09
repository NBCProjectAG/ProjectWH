#include "WHLichScythe.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "WHLichOrb.h"

#include "UObject/ConstructorHelpers.h"
#include "Components/DecalComponent.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Combat/WHCombatStatics.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "ProceduralMeshComponent.h"
#include "Net/UnrealNetwork.h"

AWHLichSlamChips::AWHLichSlamChips()
{
    PrimaryActorTick.bCanEverTick=true;
    Chips=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("FracturedGround"));
    SetRootComponent(Chips);
    Chips->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Chips->SetCastShadow(true);
    Chips->SetCanEverAffectNavigation(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Surface(TEXT("/Game/WH/Monster/VFX/Lich/RoyalSeal/M_ReaperBrokenBedrock"));
    Chips->SetMaterial(0,Surface.Object);
}

void AWHLichSlamChips::EruptBand(uint8 Band,float Radius,float Interval,float Yaw)
{
    Duration=FMath::Clamp(Interval*.95f,.25f,.58f);
    SetLifeSpan(Duration*1.15f+.2f);
    FRandomStream Random(HashCombine(GetTypeHash(FMath::RoundToInt(Yaw*10)),Band));
    const FRotator Decal(-90,Yaw,0);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ScytheBedrock),false,GetOwner());
    Query.bReturnFaceIndex=true;
    FCollisionObjectQueryParams Types(ECC_WorldStatic);
    Types.AddObjectTypesToQuery(ECC_WorldDynamic);
    TArray<TArray<int32>> Sections;
    Sections.AddDefaulted(); // Section zero is the dark exposed edge.
    TArray<UMaterialInterface*> Surfaces;
    TArray<FLinearColor> Colors;
    TArray<FVector2D> UV;
    auto Triangle=[&](FVector A,FVector B,FVector C,FLinearColor Tint,int32 Section){
        const int32 N=Rest.Num();
        Rest.Append({A,B,C});
        // Unreal's front-face winding is clockwise; the normal points out of the slab.
        Sections[Section].Append({N,N+2,N+1});
        Colors.Append({Tint,Tint,Tint});
        for (FVector V : {A,B,C}) {
            const FVector WorldV=V+GetActorLocation();
            UV.Add(FVector2D(WorldV.X,WorldV.Y)*.01f);
        }
    };
    auto Frac=[](float X){return X-FMath::FloorToFloat(X);};
    for (int32 Ray=-6; Ray<=6; ++Ray)
    {
        const float Seed=Frac(FMath::Sin(Ray*31.17f+4.7f)*1453.6f);
        // Use the same radial trunk as the decal; the two banks share its bends.
        auto Seam=[&](float R){
            const float K=R*17.f+Seed*5.f,J=FMath::FloorToFloat(K);
            auto Bend=[&](float N){return Frac(FMath::Sin(N*19.3f+Seed*31.f)*732.1f);};
            const float A=Ray*(2.f*PI/13.f)+.083f*(FMath::Lerp(Bend(J),Bend(J+1),Frac(K))-.5f)+.039f*FMath::Sin(R*13+Seed*10);
            return Decal.RotateVector(FVector(0,FMath::Sin(A),FMath::Cos(A)))*(R*Radius);
        };
        for (float Sign : {-1.f,1.f})
        {
            const float Limit=(Band+1)/3.f;
            float Start=Band/3.f+Random.FRandRange(.008f,.036f);
            while (Start<Limit-.026f)
            {
                const float End=FMath::Min(Limit-.003f,Start+Random.FRandRange(.049f,.16f));
                const float Mid=FMath::Lerp(Start,End,Random.FRandRange(.32f,.67f));
                const FVector A=Seam(Start), B=Seam(End), M=Seam(Mid);
                Start=End+Random.FRandRange(.002f,.011f);
                TArray<FHitResult> Hits;
                const FVector World=GetActorLocation()+M;
                GetWorld()->LineTraceMultiByObjectType(Hits,World+FVector::UpVector*130,World-FVector::UpVector*150,Types,Query);
                const FHitResult* Ground=Hits.FindByPredicate([](const FHitResult& H){return H.ImpactNormal.Z>.55f && H.GetActor() && !H.GetActor()->IsA<APawn>() && H.GetComponent() && H.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn)==ECR_Block;});
                if (!Ground) continue;
                const FVector Up=Ground->ImpactNormal;
                const FVector Along=FVector::VectorPlaneProject(B-A,Up).GetSafeNormal();
                const FVector Out=FVector::CrossProduct(Up,Along)*Sign;
                const float Length=(B-A).Size();
                const float Width=FMath::Min(Length*Random.FRandRange(.31f,.76f),Mid*Radius*.18f);
                const FVector Floor=Ground->ImpactPoint-GetActorLocation()-Up*1.2f;
                auto OnFloor=[&](FVector V){return Floor+FVector::VectorPlaneProject(V-M,Up);};
                const FVector Root=OnFloor(M)+Out*Width;
                // The far lip is a hinge in the ground. The split face peels up toward the crack.
                const FVector Rim[]={OnFloor(A)+Out*2.f,OnFloor(M)+Out*Random.FRandRange(1.f,5.f),
                    OnFloor(B)+Out*2.f,OnFloor(B)-Along*(Length*.13f)+Out*(Width*.69f),
                    Root+Along*(Length*Random.FRandRange(.10f,.30f)),Root-Along*(Length*Random.FRandRange(.08f,.27f)),
                    OnFloor(A)+Along*(Length*.12f)+Out*(Width*.45f)};
                const FVector Cap=OnFloor(M)+Out*(Width*.49f)+Up*Random.FRandRange(1.f,4.f);
                const float Tone=Random.FRandRange(.68f,1.36f);
                const FLinearColor Face(.085f*Tone,.067f*Tone,.055f*Tone,1.f);
                int32 Slot=0;
                UMaterialInterface* FloorMat=Ground->FaceIndex!=INDEX_NONE ?
                    Ground->GetComponent()->GetMaterialFromCollisionFaceIndex(Ground->FaceIndex,Slot) : nullptr;
                if (!FloorMat) FloorMat=Ground->GetComponent()->GetMaterial(0);
                if (!FloorMat) FloorMat=Chips->GetMaterial(0);
                const int32 TopSection=Surfaces.AddUnique(FloorMat)+1;
                if (!Sections.IsValidIndex(TopSection)) Sections.AddDefaulted();
                FChip& Chip=Burst.AddDefaulted_GetRef();
                Chip.First=Rest.Num();Chip.Pivot=Root;Chip.Axis=FVector::CrossProduct(-Out,Up).GetSafeNormal();
                Chip.Delay=.15f*(1.f-FMath::Sqrt(1.f-(Mid*3.f-Band)))+Random.FRandRange(0.f,.024f);
                Chip.Angle=Random.FRandRange(.43f,.81f);Chip.Duration=Duration*Random.FRandRange(.77f,1.14f);
                const FVector Depth=Up*(Width*.14f+2.5f);
                for(int32 I=0;I<UE_ARRAY_COUNT(Rim);++I){
                    const FVector V=Rim[I],W=Rim[(I+1)%UE_ARRAY_COUNT(Rim)];
                    if(Sign>0) Triangle(Cap,V,W,FLinearColor::White,TopSection); else Triangle(Cap,W,V,FLinearColor::White,TopSection);
                    if(Sign>0) { Triangle(V,V-Depth,W,Face,0);Triangle(W,V-Depth,W-Depth,Face,0); }
                    else { Triangle(W,V-Depth,V,Face,0);Triangle(W,W-Depth,V-Depth,Face,0); }
                }
                Chip.End=Rest.Num();
            }
        }
    }
    Points=Rest; Normals.SetNumUninitialized(Rest.Num());
    for(int32 I=0;I<Rest.Num();I+=3)
        Normals[I]=Normals[I+1]=Normals[I+2]=FVector::CrossProduct(Rest[I+1]-Rest[I],Rest[I+2]-Rest[I]).GetSafeNormal();
    for(int32 Section=0;Section<Sections.Num();++Section){
        if (Section>0) Chips->SetMaterial(Section,Surfaces[Section-1]);
        Chips->CreateMeshSection_LinearColor(Section,Points,Sections[Section],Normals,UV,Colors,{},false);
    }
}

void AWHLichSlamChips::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Age+=DeltaSeconds;
    for(const FChip& Chip:Burst){
        const float T=FMath::Clamp((Age-Chip.Delay)/Chip.Duration,0.f,1.f);
        const float Rise=FMath::SmoothStep(0.f,.29f,T)*(1.f-FMath::SmoothStep(.40f,1.f,T));
        const FQuat Tilt(Chip.Axis,Chip.Angle*Rise);
        for(int32 I=Chip.First;I<Chip.End;I+=3){
            for(int32 J=I;J<I+3;++J) Points[J]=Chip.Pivot+Tilt.RotateVector(Rest[J]-Chip.Pivot);
            Normals[I]=Normals[I+1]=Normals[I+2]=FVector::CrossProduct(Points[I+1]-Points[I],Points[I+2]-Points[I]).GetSafeNormal();
        }
    }
    for(int32 Section=0;Section<Chips->GetNumSections();++Section)
        Chips->UpdateMeshSection_LinearColor(Section,Points,Normals,{}, {}, {});
}

UWHLichScythe::UWHLichScythe()
{
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> WindMaterial(TEXT("/Game/WH/Monster/VFX/Lich/M_LichOrbWind.M_LichOrbWind"));
    TrailMaterial = WindMaterial.Object;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> HeldWeapon(TEXT("/Game/WH/Monster/Mesh/Lich/AbyssalReaper/SM_ReaperSlamScythe.SM_ReaperSlamScythe"));
    HeldScytheMesh = HeldWeapon.Object;
    static ConstructorHelpers::FObjectFinder<USoundBase> Swing(TEXT("/Game/WH/Monster/Audio/Lich/SW_LichScytheSwing"));
    static ConstructorHelpers::FObjectFinder<USoundAttenuation> Attenuation(TEXT("/Game/WH/Monster/Audio/Lich/ATT_LichScytheSwing"));
    static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Dust(TEXT("/Game/WH/Monster/VFX/Champion/Rockfall/Dust/NS_RockfallDust"));
    static ConstructorHelpers::FObjectFinder<USoundBase> Impact(TEXT("/Game/WH/Monster/Audio/Champion/SW_ChampionGroundImpact"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Fracture(TEXT("/Game/WH/Monster/VFX/Lich/RoyalSeal/M_Lich_ScytheFissures"));
    SlamFissureMaterial = Fracture.Object;
    SlamImpactDust = Dust.Object;
    SlamImpactSound = Impact.Object;
    SwingSound = Swing.Object;
    SwingAttenuation = Attenuation.Object;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Bands(TEXT("/Game/WH/Monster/VFX/Lich/RoyalSeal/M_Lich_ScytheOutwardBands"));
    SlamBandMaterial = Bands.Object;
    Range=600.f; Cost=.85f;
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.bStartWithTickEnabled=false;
    SetIsReplicatedByDefault(true);
}

void UWHLichScythe::BeginPlay()
{
    Super::BeginPlay();
    Spells=GetOwner()->FindComponentByClass<UWHLichOrbCast>();
    if (GroundMaterial && GetNetMode()!=NM_DedicatedServer)
    {
#if WITH_EDITOR
        GroundMaterial->CacheShaders();
#endif
        GroundWarning=NewObject<UDecalComponent>(GetOwner());
        GroundWarning->SetVisibility(false);
        GroundWarning->FadeScreenSize=0.f;
        GroundWarning->SortOrder=2;
        GroundWarning->SetDecalMaterial(UMaterialInstanceDynamic::Create(GroundMaterial,GroundWarning));
        GroundWarning->RegisterComponent();
    }

}

double UWHLichScythe::Clock() const
{
    const auto* State=GetWorld()->GetGameState();
    return State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

bool UWHLichScythe::CanPlanFor_Implementation(APawn* Target) const
{
    return IsValid(Target) && Motion && BladeMaterial && Spells && Spells->CanChooseSpell()
        && !IsSkillRunning_Implementation() && Clock()>=ReadyAt
        && FVector::DistSquared2D(Target->GetActorLocation(),GetOwner()->GetActorLocation())<=FMath::Square(Range);
}

bool UWHLichScythe::StartSkill_Implementation(APawn* Target)
{
    auto* Boss=::Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Boss || !Boss->HasAuthority() || Boss->IsDead() || !CanPlanFor_Implementation(Target)) return false;
    const auto* AI = Boss->FindComponentByClass<UWHLichCombatAI>();
    const bool bReaper = AI && AI->IsTransformedReaper();
    StrikeCount = bReaper ? 4 : (AI && AI->UsesEmpoweredOrb() ? 3 : 1);
    Cast.Strike = 0;
    ComboTarget = Target;
    ReadyAt = Clock() + Cooldown;
    BeginStrike(*Target);
    return true;
}

void UWHLichScythe::BeginStrike(APawn& Target)
{
    ++Cast.Strike;
    Cast.bSlam = Cast.Strike == 4;
    Cast.Start = Clock();
    if (Cast.bSlam)
    {
        const FVector Feet = Target.GetNavAgentLocation();
        FCollisionQueryParams Query(SCENE_QUERY_STAT(ReaperSlamFloor), false, GetOwner());
        Query.AddIgnoredActor(&Target);
        FHitResult Floor;
        if (!GetWorld()->LineTraceSingleByChannel(Floor, Feet + FVector::UpVector*60.f,
            Feet - FVector::UpVector*1200.f, ECC_Visibility, Query) || Floor.ImpactNormal.Z < .5f) {
            CancelSkill_Implementation();
            return;
        }
        Cast.Origin = Floor.ImpactPoint;
        FVector Velocity = Target.GetVelocity();
        Velocity.Z = 0.f;
        const FVector Lead = (Velocity * FMath::Clamp(SlamLeadSeconds, 0.f, CurrentWarning()+Sweep)).GetClampedToMaxSize(350.f);
        if (!Lead.IsNearlyZero())
        {
            const FVector SightStart = Cast.Origin + FVector::UpVector * 60.f;
            FHitResult Ahead;
            if (!GetWorld()->LineTraceTestByChannel(SightStart, SightStart + Lead, ECC_Visibility, Query)
                && GetWorld()->LineTraceSingleByChannel(Ahead, SightStart + Lead, SightStart + Lead - FVector::UpVector*180.f, ECC_Visibility, Query)
                && Ahead.ImpactNormal.Z >= .5f && !::Cast<APawn>(Ahead.GetActor()))
                Cast.Origin = Ahead.ImpactPoint;
        }
        Cast.Yaw = (Target.GetActorLocation()-GetOwner()->GetActorLocation()).Rotation().Yaw;
        UE_LOG(LogTemp, Verbose, TEXT("Lich slam: target speed %.1f, lead %.1f cm"), Velocity.Size2D(), FVector::Dist2D(Feet, Cast.Origin));
        NextSlamBand = 0;
    }
    else
    {
        const float Turn = FMath::FRandRange(60.f, 180.f) * (FMath::RandBool() ? 1.f : -1.f);
        SpawnBearing = Cast.Strike == 1 ? FMath::FRandRange(-180.f, 180.f) : FRotator::NormalizeAxis(SpawnBearing + Turn);
        Cast.bReverse = FMath::RandBool();
        // Solve the yaw from the visible blade's windup position. Mirroring the
        // weapon changes that position even if the pivot yaw stays the same.
        const FVector MidBlade(514.f, 186.f, 0.f);
        Cast.Yaw = 0.f;
        const FRotator LocalMid(0.f, 0.f, Cast.bReverse ? 176.f : 4.f);
        Cast.Origin = -LocalMid.RotateVector(MidBlade * WeaponScale);
        const FVector SpawnOffset = WeaponPose(0.f, 1.f).TransformPosition(MidBlade);
        Cast.Yaw = FRotator::NormalizeAxis(SpawnBearing - SpawnOffset.Rotation().Yaw);
        Cast.Origin = Target.GetActorLocation() + FRotator(0.f, Cast.Yaw, 0.f).RotateVector(Cast.Origin);
    }
    Struck.Reset();
    LastPhase = 0.f;
    Spells->PlayCast(Motion, Motion->GetPlayLength() / (CurrentWarning() + Sweep + Recovery));
    Refresh();
    GetOwner()->ForceNetUpdate();
}

void UWHLichScythe::Refresh()
{
    const bool Active=IsSkillRunning_Implementation();
    if (!Active || !Cast.bSlam) { FissureInk.Reset(); VisibleFissureBand=INDEX_NONE; }
    SetComponentTickEnabled(Active);
    if (Active && Cast.bSlam && GetNetMode()!=NM_DedicatedServer && SlamBandMaterial)
    {
        if (!SlamBands)
        {
            SlamBands = NewObject<UDecalComponent>(GetOwner());
            SlamInk = UMaterialInstanceDynamic::Create(SlamBandMaterial,SlamBands);
            SlamBands->SetDecalMaterial(SlamInk);
            SlamBands->SetFadeScreenSize(0.f);
            SlamBands->SortOrder=3;
            SlamBands->RegisterComponent();
        }
        SlamBands->DecalSize=FVector(70.f,SlamOuterRadius,SlamOuterRadius);
        SlamBands->SetWorldLocationAndRotation(Cast.Origin,FRotator(-90,0,0));
        SlamInk->SetScalarParameterValue(TEXT("Phase"),-1.f);
    }
    else if (SlamBands)
    {
        SlamBands->DestroyComponent();
        SlamBands=nullptr;
        SlamInk=nullptr;
    }
    if (GroundWarning) GroundWarning->SetVisibility(false);
    if (Active && !Cast.bSlam && GetNetMode()!=NM_DedicatedServer && Clock()-Cast.Start < CurrentWarning()+Sweep) ShowGroundWarning();
    if ((!Active || Cast.bSlam) && Trail) { Trail->DestroyComponent(); Trail = nullptr; }
    if ((!Active || Cast.bSlam) && Blade) {Blade->DestroyComponent(); Blade=nullptr;}
    if ((!Active || !Cast.bSlam) && SlamBlade) {SlamBlade->DestroyComponent(); SlamBlade=nullptr;}
}

void UWHLichScythe::CancelSkill_Implementation()
{
    if (!GetOwner()->HasAuthority() || !IsSkillRunning_Implementation()) return;

    ComboTarget.Reset();
    Cast.Start=-1.; Refresh(); Struck.Reset();
    auto* Boss=::Cast<AWHMonsterCharacterBase>(GetOwner());
    if (Boss && !Boss->IsDead() && Spells && !Spells->bHeavyStaggerActive) Spells->FinishCast();
    GetOwner()->ForceNetUpdate();
}

namespace
{
FVector ScytheSpine(float Along)
{
    if (Along <= .5f) return FVector(FMath::Lerp(-48.f,500.f,Along*2.f),0,0);
    const float T = (Along-.5f)*2.f;
    return FVector(500.f + 75.f*FMath::Sin(PI*T) - 158.f*T*T, 310.f*T, 0);
}
// Terminal vertex of the long cutting blade in SM_ReaperSlamScythe local space.
const FVector SlamContact(296.8532f,269.6358f,0.f);

float CuttingBladeWidth(float T)
{
    return (1.f-T)*(26.f+38.f*FMath::Sin(PI*T));
}

FVector CuttingBladePoint(float T,float Across)
{
    const FVector Local=ScytheSpine(.5f+.5f*T);
    const FVector Tangent(75.f*PI*FMath::Cos(PI*T)-316.f*T,310.f,0.f);
    const FVector Side=FVector::CrossProduct(FVector::UpVector,Tangent).GetSafeNormal();
    return Local+Side*(Across*CuttingBladeWidth(T));
}
}

FTransform UWHLichScythe::WeaponPose(float Phase,float Growth) const
{
    if (Cast.bSlam)
    {
        const FVector Forward = FRotator(0,Cast.Yaw,0).Vector();
        const auto RotationAt = [&Forward](float Degrees)
        {
            const float Angle = FMath::DegreesToRadians(Degrees);
            const FVector Shaft = Forward*FMath::Cos(Angle) + FVector::UpVector*FMath::Sin(Angle);
            const FVector Hook = Forward*FMath::Sin(Angle) - FVector::UpVector*FMath::Cos(Angle);
            return FRotationMatrix::MakeFromXY(Shaft, Hook).ToQuat();
        };
        const FVector Butt = ScytheSpine(0.f);
        const float SlamScale = WeaponScale * .644f;
        constexpr float ImpactAngle = 27.f; // Pitch the hooked point into the ground with the spine above it.
        const FQuat ImpactRotation = RotationAt(ImpactAngle);
        const FVector FixedButt = Cast.Origin - ImpactRotation.RotateVector((SlamContact-Butt)*SlamScale);
        const FQuat Rotation = RotationAt(FMath::Lerp(70.f,ImpactAngle,Phase));
        const float Scale = Growth*SlamScale;
        return FTransform(Rotation,FixedButt-Rotation.RotateVector(Butt*Scale),FVector(Scale));
    }
    const float Direction = Cast.bReverse ? -1.f : 1.f;
    const FVector Across = FRotator(0,Cast.Yaw+90.f,0).Vector();
    const float Lower = FMath::SmoothStep(0.f,.50f,Phase);
    const FVector Pivot = Cast.Origin + Across*(Direction*(Phase-.5f)*180.f*WeaponScale)
        + FVector::UpVector*(180.f*(1.f-Lower));
    const FRotator Rotation(18.f*(1.f-Lower),Cast.Yaw+Direction*(Phase-.5f)*Arc,Cast.bReverse ? 176.f : 4.f);
    return FTransform(Rotation,Pivot,FVector(Growth*WeaponScale));
}

void UWHLichScythe::ShowGroundWarning()
{
    if (!GroundWarning) return;
    // Rasterize the swept weapon once. World-space UVs keep the decal registered to its damage path.
    constexpr int32 Size=512;
    constexpr int32 Samples=Size*2;
    const float Extent=660.f*WeaponScale+40.f;
    TArray<uint8> Coverage;
    Coverage.SetNumZeroed(Samples*Samples);
    // Fill continuous swept ribbons at twice the output resolution.
    uint8 PhaseByte = 1;
    auto FillTriangle=[&](FVector2D A,FVector2D B,FVector2D C)
    {
        if (B.Y<A.Y) Swap(A,B);
        if (C.Y<B.Y) Swap(B,C);
        if (B.Y<A.Y) Swap(A,B);
        if (C.Y-A.Y<UE_SMALL_NUMBER) return;
        const int32 First=FMath::Clamp(FMath::CeilToInt(A.Y-.5),0,Samples);
        const int32 End=FMath::Clamp(FMath::CeilToInt(C.Y-.5),0,Samples);
        for (int32 Y=First;Y<End;++Y)
        {
            const double Row=Y+.5;
            const FVector2D& S=Row<B.Y ? A : B;
            const FVector2D& E=Row<B.Y ? B : C;
            const double L=FMath::Lerp(A.X,C.X,(Row-A.Y)/(C.Y-A.Y));
            const double R=FMath::Lerp(S.X,E.X,(Row-S.Y)/(E.Y-S.Y));
            const int32 X0=FMath::Clamp(FMath::CeilToInt(FMath::Min(L,R)-.5),0,Samples);
            const int32 X1=FMath::Clamp(FMath::CeilToInt(FMath::Max(L,R)-.5),0,Samples);
            if (X1>X0) FMemory::Memset(&Coverage[Y*Samples+X0],PhaseByte,X1-X0);
        }
    };
    auto FillQuad=[&](FVector2D A,FVector2D B,FVector2D C,FVector2D D)
    {
        FillTriangle(A,B,C);
        FillTriangle(A,C,D);
    };
    constexpr int32 Segments=32;
    FVector2D Previous[Segments+1][2],Current[Segments+1][2];
    FVector Edges[Segments+1][2];
    for (int32 J=0;J<=Segments;++J)
        for (int32 Side=0;Side<2;++Side)
            Edges[J][Side]=CuttingBladePoint(float(J)/Segments,Side ? 1.f : -1.f);
    const int32 Phases=FMath::Max(12,FMath::CeilToInt(Arc/2.f));
    TArray<uint8> CutLine;
    CutLine.SetNumZeroed(Size*Size);
    FVector2D PreviousCenter = FVector2D::ZeroVector;
    for (int32 I=0;I<=Phases;++I)
    {
        const FTransform Pose=WeaponPose(float(I)/Phases,1.f);
        PhaseByte = 1 + FMath::RoundToInt(254.f * I / Phases);
        // Follow the middle of the blade's radial footprint from its actual windup pose.
        FVector Near = Edges[0][0], Far = Near;
        for (const auto& Pair : Edges)
            for (const FVector& P : Pair)
            {
                if (P.SizeSquared2D() < Near.SizeSquared2D()) Near = P;
                if (P.SizeSquared2D() > Far.SizeSquared2D()) Far = P;
            }
        const FVector Mid = Pose.TransformPosition((Near + Far) * .5f) - Cast.Origin;
        const FVector2D Center = FVector2D(Mid.X, Mid.Y) * (Size / (2.f * Extent)) + FVector2D(Size*.5f);
        if (I)
        {
            const FVector2D Delta = Center - PreviousCenter;
            for (int32 Y=FMath::Max(0,FMath::FloorToInt(FMath::Min(Center.Y,PreviousCenter.Y)-3)); Y<=FMath::Min(Size-1,FMath::CeilToInt(FMath::Max(Center.Y,PreviousCenter.Y)+3)); ++Y)
                for (int32 X=FMath::Max(0,FMath::FloorToInt(FMath::Min(Center.X,PreviousCenter.X)-3)); X<=FMath::Min(Size-1,FMath::CeilToInt(FMath::Max(Center.X,PreviousCenter.X)+3)); ++X)
                {
                    const FVector2D Offset = FVector2D(X+.5,Y+.5)-PreviousCenter;
                    const double T = FMath::Clamp((Offset|Delta)/FMath::Max(1.e-6,Delta.SizeSquared()),0.,1.);
                    const float Dist = (Offset-T*Delta).Size();
                    CutLine[Y*Size+X] = FMath::Max(CutLine[Y*Size+X],uint8(255.f*(1.f-FMath::SmoothStep(.65f,2.2f,Dist))));
                }
        }
        PreviousCenter=Center;
        for (int32 J=0;J<=Segments;++J)
        {
            for (int32 Side=0;Side<2;++Side)
            {
                const FVector P=Pose.TransformPosition(Edges[J][Side])-Cast.Origin;
                Current[J][Side]=FVector2D(P.X,P.Y)*(Samples/(2.f*Extent))+FVector2D(Samples*.5);
                if (I && J) FillQuad(Previous[J-1][Side],Previous[J][Side],Current[J][Side],Current[J-1][Side]);
            }
            if (J && (I==0 || I==Phases)) FillQuad(Current[J-1][0],Current[J][0],Current[J][1],Current[J-1][1]);
        }
        if (I) FillQuad(Previous[0][0],Previous[0][1],Current[0][1],Current[0][0]);
        FMemory::Memcpy(Previous,Current,sizeof(Current));
    }
    UTexture2D* Mask=UTexture2D::CreateTransient(Size,Size,PF_B8G8R8A8);
    Mask->SRGB=true;
    Mask->Filter=TF_Bilinear;
    Mask->AddressX=TA_Clamp;
    Mask->AddressY=TA_Clamp;
    auto& Data=Mask->GetPlatformData()->Mips[0].BulkData;
    FColor* Pixels=static_cast<FColor*>(Data.Lock(LOCK_READ_WRITE));
    FMemory::Memzero(Pixels,Size*Size*sizeof(FColor));
    for (int32 Y=2;Y<Size-2;++Y)
        for (int32 X=2;X<Size-2;++X)
        {
            const int32 K=2*Y*Samples+2*X;
            int32 Count=0, Boundary=0, PhaseSum=0;
            for (int32 DY=0;DY<2;++DY)
                for (int32 DX=0;DX<2;++DX)
                {
                    const int32 P=K+DY*Samples+DX;
                    if (!Coverage[P]) continue;
                    ++Count;
                    PhaseSum+=Coverage[P]-1;
                    Boundary+=(!Coverage[P-4] || !Coverage[P+4] || !Coverage[P-4*Samples] || !Coverage[P+4*Samples]);
                }
            if (Count)
                Pixels[Y*Size+X]=FLinearColor((.28f*Count+.66f*Boundary)/4.f,PhaseSum/(254.f*Count),CutLine[Y*Size+X]/255.f,1.f).ToFColorSRGB();
        }
    Data.Unlock();
    Mask->UpdateResource();
    GroundWarning->DecalSize=FVector(150.f,Extent,Extent);
    auto* Material=::CastChecked<UMaterialInstanceDynamic>(GroundWarning->GetDecalMaterial());
    Material->SetTextureParameterValue(TEXT("SweepMask"),Mask);
    Material->SetVectorParameterValue(TEXT("MaskBounds"),FLinearColor(Cast.Origin.X,Cast.Origin.Y,1.f/(2.f*Extent),0));

    GroundWarning->SetWorldLocationAndRotation(Cast.Origin-FVector::UpVector*95.f,FRotator(-90,0,0));
    Material->SetVectorParameterValue(TEXT("CutProgress"),FLinearColor(0.f,-.1f,0.f,0.f));
    GroundWarning->SetVisibility(true);
}
void UWHLichScythe::DrawTrail(float Elapsed)
{
    const float First = FMath::Max(0.f, Elapsed - TrailLifetime);
    const float Last = FMath::Min(Elapsed, Sweep);
    if (!TrailMaterial || First >= Last || TrailLifetime <= 0.f)
    {
        if (Trail) Trail->SetVisibility(false);
        return;
    }

    // Trace both edges and the heel, as in the ground warning mask.
    constexpr int32 Rows = 25, Segments = 32, Columns = 2 * Segments + 1;
    FVector Perimeter[Columns];
    for (int32 Col = 0; Col < Columns; ++Col)
    {
        const float U = 1.f - FMath::Abs(Col - Segments) / float(Segments);
        Perimeter[Col] = CuttingBladePoint(U, Col <= Segments ? 1.f : -1.f);
    }
    TArray<FVector> Points;
    TArray<FLinearColor> Colors;
    Points.Reserve(Rows * Columns);
    Colors.Reserve(Rows * Columns);
    for (int32 Row = 0; Row < Rows; ++Row)
    {
        const float Time = FMath::Lerp(First, Last, float(Row) / (Rows - 1));
        const FTransform Pose = WeaponPose(FMath::SmoothStep(0.f, Sweep, Time), 1.f);
        const float Fade = FMath::SmoothStep(0.f, .75f, 1.f - (Elapsed - Time) / TrailLifetime);
        for (int32 Col = 0; Col < Columns; ++Col)
        {
            Points.Add(Pose.TransformPosition(Perimeter[Col]) - Cast.Origin);
            const float U = 1.f - FMath::Abs(Col - Segments) / float(Segments);
            const float Highlight = FMath::Exp(-FMath::Square((U - .90f) / .09f));
            Colors.Emplace(.23f + .52f * Highlight, .06f + .26f * Highlight,
                .84f + .16f * Highlight, Fade * .85f);
        }
    }
    if (!Trail)
    {
        TArray<int32> Indices;
        for (int32 Row = 1; Row < Rows; ++Row)
            for (int32 Col = 0; Col < Columns; ++Col)
            {
                const int32 I = Row * Columns + Col;
                const int32 J = Row * Columns + (Col + 1) % Columns;
                Indices.Append({I - Columns, J - Columns, J, I - Columns, J, I});
            }
        // Close the moving end faces with the full blade cross section.
        for (const int32 Base : {0, (Rows - 1) * Columns})
            for (int32 Col = 0; Col < Segments; ++Col)
            {
                const int32 A = Base + Col, B = Base + Columns - 1 - Col;
                Indices.Append({A, B, B - 1, A, B - 1, A + 1});
            }
        Trail = NewObject<UProceduralMeshComponent>(GetOwner());
        Trail->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Trail->SetCanEverAffectNavigation(false);
        Trail->SetCastShadow(false);
        Trail->SetWorldLocation(Cast.Origin);
        Trail->SetMaterial(0, TrailMaterial);
        Trail->CreateMeshSection_LinearColor(0, Points, Indices, {}, {}, Colors, {}, false);
        Trail->RegisterComponent();
    }
    else
    {
        Trail->SetWorldLocation(Cast.Origin);
        Trail->SetVisibility(true);
        Trail->UpdateMeshSection_LinearColor(0, Points, {}, {}, Colors, {}, false);
    }
}

void UWHLichScythe::DrawBlade(float Phase,float Growth)
{
    if (Cast.bSlam)
    {
        if (!SlamBlade)
        {
            SlamBlade = NewObject<UStaticMeshComponent>(GetOwner());
            SlamBlade->SetStaticMesh(HeldScytheMesh);
            SlamBlade->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            SlamBlade->SetCanEverAffectNavigation(false);
            SlamBlade->SetCastShadow(false);
            SlamBlade->RegisterComponent();
        }
        SlamBlade->SetVisibility(true);
        SlamBlade->SetWorldTransform(WeaponPose(Phase,Growth));
        return;
    }
    if (!Blade)
    {
        Blade=NewObject<UProceduralMeshComponent>(GetOwner());
        Blade->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Blade->SetCanEverAffectNavigation(false);
        Blade->SetCastShadow(false);
        Blade->SetMaterial(0,BladeMaterial);
        TArray<FVector> Vertices;
        TArray<FVector2D> UV;
        TArray<int32> Indices;
        // Each section has a faceted cross-section. UV.y selects iron, bevel or rune.
        auto Strip = [&](int32 Steps, auto Center, auto Width, float Thickness,float Shade,float Bevel,int32 EdgeIndex=4)
        {
            constexpr int32 Sides=8;
            const int32 Base=Vertices.Num();
            for (int32 I=0; I<=Steps; ++I)
            {
                const float T=float(I)/Steps;
                const FVector Axis=(Center(FMath::Min(1.f,T+.002f))-Center(FMath::Max(0.f,T-.002f))).GetSafeNormal();
                const FVector Side=FVector::CrossProduct(FVector::UpVector,Axis).GetSafeNormal();
                const float R=FMath::Max(.05f,Width(T));
                for (int32 J=0; J<Sides; ++J)
                {
                    const float Angle=2.f*PI*J/Sides;
                    Vertices.Add(Center(T)+R*(FMath::Cos(Angle)*Side+FMath::Sin(Angle)*Thickness*FVector::UpVector));
                    UV.Emplace(T,J==EdgeIndex ? Bevel : Shade+.08f*FMath::Abs(FMath::Sin(Angle)));
                    if (I<Steps)
                    {
                        const int32 A=Base+I*Sides+J,B=Base+I*Sides+(J+1)%Sides;
                        Indices.Append({A,B,A+Sides,B,B+Sides,A+Sides});
                    }
                }
            }
            for (int32 J=1;J<Sides-1;++J)
            {
                const int32 End=Base+Steps*Sides;
                Indices.Append({Base,Base+J+1,Base+J,End,End+J,End+J+1});
            }
        };
        Strip(24,[](float T){return ScytheSpine(.5f*T);},[](float T){return 5.f+3.f*T;},1.f,.16f,.40f);
        Strip(40,[](float T){return ScytheSpine(.5f+.5f*T);},CuttingBladeWidth,.39f,.22f,.99f,0);
        // The barbed poll and ferrules balance the long crescent.
        Strip(14,[](float T){return FVector(490.f+31.f*FMath::Sin(PI*T)-44.f*T,-104.f*T,0);},[](float T){return 26.f*(1.f-T);},.55f,.16f,.65f);
        for (int32 I=0;I<3;++I)
        {
            const float X=405.f+I*30.f;
            Strip(8,[X](float T){return FVector(X-35.f*T,-48.f*T*T,0);},[](float T){return 14.f*(1.f-T);},.65f,.12f,.63f);
        }
        for (float X : {-43.f,65.f,378.f,405.f,454.f})
        {
            Strip(8,[X](float T){return FVector(X+18.f*T,0,0);},[](float T){return 7.f+7.f*FMath::Sin(PI*T);},1.f,.24f,.62f);
        }
        Strip(16,[](float T){return FVector(459.f+62.f*T,0,0);},[](float T){return 9.f+21.f*FMath::Sin(PI*T);},.83f,.56f,.94f);
        Blade->CreateMeshSection_LinearColor(0,Vertices,Indices,{},UV,{},{},false);
        Blade->RegisterComponent();
    }
    Blade->SetVisibility(true);
    Blade->SetWorldTransform(WeaponPose(Phase,Growth));
}
void UWHLichScythe::HitSweep(float From,float To)
{
    for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
    {
        auto* P=::Cast<ACharacter>(It->Get()->GetPawn());
        if (!P || Struck.Contains(P)) continue;
        auto* Capsule=P->GetCapsuleComponent();
        const FVector Pos=P->GetActorLocation();
        if (FMath::Abs(Pos.Z-Cast.Origin.Z)>Capsule->GetScaledCapsuleHalfHeight()+Range*.42f) continue;
        const int32 Steps=FMath::Max(1,FMath::CeilToInt((To-From)*Arc/3.f));
        bool Contact=false;
        for (int32 I=0;I<=Steps && !Contact;++I)
        {
            const float Phase=FMath::Lerp(From,To,float(I)/Steps);
            const FTransform Pose=WeaponPose(Phase,1.f);
            const float Radius=Capsule->GetScaledCapsuleRadius();
            const FVector CapAxis=FVector::UpVector*(Capsule->GetScaledCapsuleHalfHeight()-Radius);
            for (int32 Rail=-4;Rail<=4 && !Contact;++Rail)
            {
                const float Across=Rail*.25f;
                FVector Prev=Pose.TransformPosition(CuttingBladePoint(0.f,Across));
                for (int32 J=1;J<=16 && !Contact;++J)
                {
                    const float T=J/16.f;
                    const FVector Next=Pose.TransformPosition(CuttingBladePoint(T,Across));
                    FVector OnBlade,OnCapsule;
                    FMath::SegmentDistToSegmentSafe(Prev,Next,Pos-CapAxis,Pos+CapAxis,OnBlade,OnCapsule);
                    const float Thickness=.39f*CuttingBladeWidth(T)*(1.f-FMath::Abs(Across))*WeaponScale;
                    Contact=FVector::DistSquared(OnBlade,OnCapsule)<=FMath::Square(Radius+Thickness);
                    Prev=Next;
                }
            }
        }
        if (!Contact) continue;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(LichScythe),false,GetOwner()); Q.AddIgnoredActor(P);
        if (GetWorld()->LineTraceTestByChannel(Cast.Origin,Pos,ECC_Visibility,Q)) continue;
        Struck.Add(P);
        ApplyScytheDamage(P,1.f);
    }
}

void UWHLichScythe::ApplyScytheDamage(APawn* Victim, float CoefficientScale)
{
    auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Victim);
    if (!ASC || FWHCombatStatics::IsInvulnerable(ASC) || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"))) || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return;
    FWHCombatStatics::ApplyRowDamage(GetOwner(),GetOwner(),ASC,DamageId,nullptr,CoefficientScale);
}

void UWHLichScythe::PlaySlamImpact_Implementation(FVector_NetQuantize10 Point, uint8 Band, float Yaw)
{
    if (GetNetMode() == NM_DedicatedServer) return;
    FActorSpawnParameters Params;
    Params.Owner=GetOwner();
    if (auto* Slabs=GetWorld()->SpawnActor<AWHLichSlamChips>(Point,FRotator::ZeroRotator,Params))
        Slabs->EruptBand(Band,SlamOuterRadius,SlamBandInterval,Yaw);
    if (Band > 0)
    {
        const int32 Count = Band == 1 ? 10 : 16;
        const float Radius = (Band+.5f)*SlamOuterRadius/3.f;
        for (int32 I=0; SlamImpactDust && I<Count; ++I)
        {
            const float Angle = 2.f*PI*(I+.25f*Band)/Count;
            const FVector Spot = FVector(Point)+FVector(FMath::Cos(Angle)*Radius,FMath::Sin(Angle)*Radius,3.f);
            UNiagaraFunctionLibrary::SpawnSystemAtLocation(this,SlamImpactDust,Spot,
                FRotator(0,FMath::RadiansToDegrees(Angle),0),FVector(.85f,.7f,.85f),true,true,ENCPoolMethod::AutoRelease);
        }
        if (SlamImpactSound) UGameplayStatics::PlaySoundAtLocation(this,SlamImpactSound,Point,.72f,1.f+.07f*Band,0.f,SwingAttenuation);
        return;
    }
    if (SlamImpactDust)
        UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, SlamImpactDust, FVector(Point)+FVector::UpVector*3.f,
            FRotator::ZeroRotator, FVector(1.15f,1.15f,.50f));

    if (SlamImpactSound)
        UGameplayStatics::PlaySoundAtLocation(this,SlamImpactSound,Point,.85f,.93f,0.f,SwingAttenuation);
}

void UWHLichScythe::UpdateFissure(float SinceImpact, float Interval)
{
    if (SinceImpact<0.f || !SlamFissureMaterial || GetNetMode()==NM_DedicatedServer) return;
    if (!FissureInk.IsValid())
    {
        auto* Mark=UGameplayStatics::SpawnDecalAtLocation(this,SlamFissureMaterial,
            FVector(70.f,SlamOuterRadius,SlamOuterRadius),Cast.Origin,FRotator(-90,Cast.Yaw,0),4.2f+2.f*Interval);
        if (!Mark) return;
        Mark->SetFadeScreenSize(0.f);
        Mark->SetSortOrder(4);
        Mark->ComponentTags.Add(TEXT("ReaperSlamFissure"));
        FissureInk=Mark->CreateDynamicMaterialInstance();
        if (!FissureInk.IsValid()) return;
    }
    const int32 Band=FMath::Clamp(FMath::FloorToInt(SinceImpact/Interval),0,2);
    const float Elapsed=SinceImpact-Band*Interval;
    if (Band!=VisibleFissureBand)
    {
        FissureInk->SetScalarParameterValue(TEXT("Birth"),GetWorld()->GetTimeSeconds()-Elapsed);
        VisibleFissureBand=Band;
    }
    const float Growth=FMath::SmoothStep(0.f,FMath::Min(.16f,Interval*.6f),Elapsed);
    FissureInk->SetScalarParameterValue(TEXT("Reach"),(Band+Growth)/3.f);
}

void UWHLichScythe::HitSlam(int32 Band)
{
    PlaySlamImpact(Cast.Origin,Band,Cast.Yaw);
    for (auto It=GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        auto* P=::Cast<ACharacter>(It->Get()->GetPawn());
        if (!P) continue;
        const FVector Feet=P->GetActorLocation()-FVector::UpVector*P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        const float DistanceSq = FVector::DistSquared2D(Feet,Cast.Origin);
        const float Width = SlamOuterRadius/3.f;
        if (FMath::Abs(Feet.Z-Cast.Origin.Z)>150.f || DistanceSq>FMath::Square((Band+1)*Width)
            || (Band>0 && DistanceSq<=FMath::Square(Band*Width))) continue;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(ReaperSlamSight),false,GetOwner());
        Q.AddIgnoredActor(P);
        if (!GetWorld()->LineTraceTestByChannel(Cast.Origin+FVector::UpVector*25.f,P->GetActorLocation(),ECC_Visibility,Q))
            ApplyScytheDamage(P,SlamDamageScale);
    }
}

void UWHLichScythe::TickComponent(float Dt,ELevelTick Tick,FActorComponentTickFunction* Fn)
{
    Super::TickComponent(Dt,Tick,Fn);
    const bool Authority=GetOwner()->HasAuthority();
    auto* Boss=::Cast<AWHMonsterCharacterBase>(GetOwner());
    if (Authority && (!Boss || Boss->IsDead() || !Spells || Spells->bHeavyStaggerActive)) {CancelSkill_Implementation();return;}
    const float Age=Clock()-Cast.Start;
    const float Windup = CurrentWarning();
    if (GroundWarning && GroundWarning->IsVisible() && Age>=Windup+Sweep) GroundWarning->SetVisibility(false);
    if (GroundWarning && GroundWarning->IsVisible())
    {
        float Draw = FMath::SmoothStep(0.f, Windup, Age);
        if (Cast.Strike == 3)
            Draw = .88f*FMath::SmoothStep(0.f, .65f*Windup, Age) + .12f*FMath::SmoothStep(.88f*Windup, Windup, Age);
        const float Erase = Age < Windup ? -.1f : FMath::SmoothStep(0.f, Sweep, Age-Windup);
        auto* MID = ::CastChecked<UMaterialInstanceDynamic>(GroundWarning->GetDecalMaterial());
        MID->SetVectorParameterValue(TEXT("CutProgress"), FLinearColor(Draw,Erase,0.f,0.f));
    }
    if (Spells && Spells->Body)
    {
        if (auto* Anim=Spells->Body->GetSingleNodeInstance(); Anim && Anim->GetCurrentAsset()==Motion)
        {
            const float PoseTime=.8f*FMath::Clamp(Age/Windup,0.f,1.f)+.5f*FMath::Clamp((Age-Windup)/Sweep,0.f,1.f)+.85f*FMath::Clamp((Age-Windup-Sweep)/Recovery,0.f,1.f);
            Anim->SetPosition(Motion->GetPlayLength()*PoseTime/2.15f,false);
        }
    }
    const float ImpactAge = Windup + Sweep;
    if (Cast.bSlam)
    {
        const float Interval=FMath::Max(.15f,SlamBandInterval);
        UpdateFissure(Age-ImpactAge,Interval);
        if (SlamInk) SlamInk->SetScalarParameterValue(TEXT("Phase"),
            Age<ImpactAge ? Age/ImpactAge-1.f : (Age-ImpactAge)/Interval);
        while (Authority && NextSlamBand<3 && Age>=ImpactAge+NextSlamBand*Interval)
            HitSlam(NextSlamBand++);
    }
    const float ReleaseAge = Cast.bSlam ? ImpactAge - FMath::Min(.24f,Sweep) : Windup;
    const float SwingTime = FMath::Clamp((Age-ReleaseAge)/(ImpactAge-ReleaseAge),0.f,1.f);
    const float Phase = Cast.bSlam ? SwingTime*SwingTime : FMath::SmoothStep(0.f,Sweep,Age-Windup);
    if (Authority && Age>=Windup && LastPhase<1.f) {
        if (!Cast.bSlam) HitSweep(LastPhase,Phase);

        LastPhase=Phase;
    }
    const float Growth=FMath::SmoothStep(0.f,.68f*Windup,Age)*(1.f-FMath::SmoothStep(0.f,.22f,Age-ImpactAge-(Cast.bSlam ? .12f : 0.f)));
    if (GetNetMode()!=NM_DedicatedServer)
    {
        if (!Cast.bSlam) DrawTrail(Age - Windup);
        if (Growth>KINDA_SMALL_NUMBER) DrawBlade(Phase,Growth);
        UMeshComponent* Visual = Cast.bSlam ? static_cast<UMeshComponent*>(SlamBlade.Get()) : static_cast<UMeshComponent*>(Blade.Get());
        if (Visual && Growth<=KINDA_SMALL_NUMBER) Visual->SetVisibility(false);
        if (SwingSound && Visual && Age >= ReleaseAge && Age < ImpactAge && LastAudibleStrike != Cast.Start)
        {
            LastAudibleStrike = Cast.Start;
            UGameplayStatics::SpawnSoundAttached(SwingSound, Visual, NAME_None, CuttingBladePoint(.55f, 1.f),
                EAttachLocation::KeepRelativeOffset, true, 1.f, 1.f, Age - ReleaseAge, SwingAttenuation);
        }
    }
    if (!Authority || Age < Windup + Sweep) return;
    if (Cast.Strike < StrikeCount)
    {
        if (Age < Windup + Sweep + .18f) return;
        APawn* Target = ComboTarget.Get();
        auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
        if (Target && Target->IsPlayerControlled() && ASC && !ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"))))
        {
            BeginStrike(*Target);
            return;
        }
        CancelSkill_Implementation();
    }
    else if (Age >= ImpactAge + (Cast.bSlam ? FMath::Max(Recovery,2.7f*FMath::Max(.15f,SlamBandInterval)) : Recovery)) CancelSkill_Implementation();
}

void UWHLichScythe::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHLichScythe,Cast);
}












