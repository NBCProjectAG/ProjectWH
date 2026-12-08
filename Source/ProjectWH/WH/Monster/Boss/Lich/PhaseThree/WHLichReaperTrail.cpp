#include "WHLichReaperTrail.h"
#include "WHReaperGreatCrescent.h"
#include "WH/Monster/Boss/Lich/Skills/WHLichCastingSeal.h"
#include "WHLichReaperStrikeTiming.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr float TrailLifetime = .24f;
    constexpr int32 TrailRows = 22, TrailColumns = 21;
    const FName PropBone(TEXT("Bip001-Prop1"));

    // Cutting edge from heel to point, in the equipped scythe bone's local space.
    const FVector TrailBladePoints[] = {
        {-6.21439, -.46976, 38.80621}, {-16.21453, -.67831, 37.73390},
        {-24.09218, -.46975, 34.47231}, {-30.58697, -.46969, 27.56729}, {-32.91015, -.46965, 23.14654}
    };

    FVector EdgeAt(float U)
    {
        const float Index = FMath::Clamp(U, 0.f, 1.f) * (UE_ARRAY_COUNT(TrailBladePoints) - 1);
        const int32 I = FMath::Min(FMath::FloorToInt(Index), static_cast<int32>(UE_ARRAY_COUNT(TrailBladePoints)) - 2);
        const FVector A = TrailBladePoints[I], B = TrailBladePoints[I + 1];
        const FVector T0 = I == 0 ? B - A : (B - TrailBladePoints[I - 1]) * .5;
        const FVector T1 = I + 2 == UE_ARRAY_COUNT(TrailBladePoints) ? B - A : (TrailBladePoints[I + 2] - A) * .5;
        return FMath::CubicInterp(A, T0, B, T1, Index - I);
    }

    // X and the two Z edges sampled across the equipped weapon in Prop1 space.
    const FVector3f LongBlade[] = {
        {0,36.01f,45.23f},{-3.29f,38.37f,44.60f},{-6.58f,38.70f,45.63f},
        {-9.87f,38.67f,43.69f},{-13.16f,39.17f,42.93f},{-16.46f,37.61f,41.70f},
        {-19.75f,36.73f,40.38f},{-23.04f,35.12f,38.19f},{-26.33f,32.62f,35.26f},
        {-29.62f,28.87f,30.93f},{-32.91f,23.15f,23.15f}
    };
    const FVector3f ShortBlade[] = {
        {0,36.01f,45.23f},{1.88f,37.34f,43.33f},{3.76f,37.61f,43.15f},
        {5.64f,38.27f,42.94f},{7.52f,38.29f,42.43f},{9.40f,37.91f,41.77f},
        {11.28f,37.23f,40.97f},{13.16f,36.46f,39.20f},{15.04f,35.12f,37.21f},
        {16.92f,33.50f,34.96f},{18.80f,31.08f,31.08f}
    };
    FVector3f BladeSection(float SignedSpan)
    {
        const auto& Shape=SignedSpan<0.f ? LongBlade : ShortBlade;
        const float Station=FMath::Clamp(FMath::Abs(SignedSpan),0.f,1.f)*(UE_ARRAY_COUNT(LongBlade)-1);
        const int32 I=FMath::Min(FMath::FloorToInt(Station),int32(UE_ARRAY_COUNT(LongBlade))-2);
        return FMath::Lerp(Shape[I],Shape[I+1],Station-I);
    }

    FTransform Interpolate(const FTransform& A, const FTransform& B, float Alpha)
    {
        return FTransform(FQuat::Slerp(A.GetRotation(), B.GetRotation(), Alpha),
            FMath::Lerp(A.GetLocation(), B.GetLocation(), Alpha), FMath::Lerp(A.GetScale3D(), B.GetScale3D(), Alpha));
    }
}

UWHLichReaperTrail::UWHLichReaperTrail(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
    SetCanEverAffectNavigation(false);
    SetCastShadow(false);
    SetAbsolute(true, true, true);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Wind(TEXT("/Game/WH/Monster/VFX/Lich/M_LichOrbWind.M_LichOrbWind"));
    if (Wind.Succeeded()) SetMaterial(0, Wind.Object);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Seal(TEXT("/Game/WH/Monster/VFX/Lich/BlackSpear/M_ReaperSpearSeal"));
    SetMaterial(3, Seal.Object);
}

void UWHLichReaperTrail::Start(USkeletalMeshComponent& Visual, UAnimSequence& Animation, float Position, float EmitStart, float EmitStop, float InReleaseTime, FVector InLocalDirection)
{
    ReleaseTime=InReleaseTime;
    LocalDirection=InLocalDirection;
    bGatherEnergy=ReleaseTime>0.f;
    StartTime = EmitStart;
    StopTime = EmitStop;
    Source = &Visual;
    SourceAnimation = &Animation;
    // The component stays at this origin while the boss and weapon fly through it.
    SetWorldLocation(Visual.GetComponentLocation());
    AddTickPrerequisiteComponent(&Visual);
    RegisterComponent();
    ExpiresAt = GetWorld()->GetTimeSeconds() + FMath::Max(0.f, StopTime + TrailLifetime - Position) + .25;
    if (ReleaseTime>Position)
        SetMaterial(2,GetMaterial(0));
    History.Reserve(48);
    Vertices.SetNumUninitialized(TrailRows * TrailColumns);
    Colors.SetNumUninitialized(TrailRows * TrailColumns);
}

void UWHLichReaperTrail::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    USkeletalMeshComponent* Visual = Source.Get();
    const UAnimSingleNodeInstance* Instance = Visual ? Visual->GetSingleNodeInstance() : nullptr;
    if (!Instance || Instance->GetAnimationAsset() != SourceAnimation.Get() || GetWorld()->GetTimeSeconds() >= ExpiresAt)
    {
        DestroyComponent();
        return;
    }

    const float Now = Instance->GetCurrentTime();
    if (Now >= StopTime + TrailLifetime)
    {
        DestroyComponent();
        return;
    }
    if (FMath::IsNearlyEqual(Now, Previous.Time)) return;

    const FTransform Weapon = Visual->GetSocketTransform(PropBone);
    if (ReleaseTime > 0.f)
    {
        const FVector Forward = GetOwner()->GetActorForwardVector();
        const FVector Center = GetOwner()->GetActorLocation() - GetComponentLocation() - Forward*95.f + FVector::UpVector*70.f;
        const FQuat Basis = FRotationMatrix::MakeFromZX(Forward, FVector::UpVector).ToQuat();
        const float Open = FMath::SmoothStep(.18f, StartTime, Now);
        const float Break = FMath::SmoothStep(StartTime, ReleaseTime, Now);
        const FTransform Plane(Basis * FQuat(FVector::UpVector, -.65f), Center);
        WHLichCastingSeal::Draw(*this, 3, Plane, 180.f, Open*(1.f-Break), 65.f*Break);
    }
    UpdateHeldCrescent(Now,Weapon);
    if (Now < Previous.Time || Now - Previous.Time > TrailLifetime ||
        FVector::DistSquared(Previous.Weapon.GetLocation(), Weapon.GetLocation()) > FMath::Square(1000.))
    {
        History.Reset();
        Previous.Time = -1.f;
        SetVisibility(false);
    }
    if (bGatherEnergy)
    {
        if (Now < StartTime) DrawGather(Now,Weapon);
        else { ClearMeshSection(1); bGatherEnergy=false; }
    }
    if (Now >= StartTime && Previous.Time < StopTime)
    {
        if (Previous.Time >= 0.f && Previous.Time < StartTime && Now > StartTime)
        {
            History.Add({StartTime, Interpolate(Previous.Weapon, Weapon, (StartTime - Previous.Time) / (Now - Previous.Time))});
        }
        if (Now <= StopTime)
        {
            History.Add({Now, Weapon});
        }
        else if (Previous.Time >= 0.f)
        {
            History.Add({StopTime, Interpolate(Previous.Weapon, Weapon, (StopTime - Previous.Time) / (Now - Previous.Time))});
        }
    }
    Previous = {Now, Weapon};
    int32 Trim = 0;
    while (Trim + 1 < History.Num() && History[Trim + 1].Time < Now - TrailLifetime) ++Trim;
    if (Trim) History.RemoveAt(0, Trim, EAllowShrinking::No);
    if (History.Num() >= 2) Draw(Now);
}

void UWHLichReaperTrail::Draw(float Now)
{
    const float First = FMath::Max(History[0].Time, Now - TrailLifetime);
    const float Last = History.Last().Time;
    if (Last <= First) return;
    const FVector Origin = GetComponentLocation();
    int32 Segment = 1;
    for (int32 Row = 0; Row < TrailRows; ++Row)
    {
        const float Time = FMath::Lerp(First, Last, float(Row) / (TrailRows - 1));
        while (Segment + 1 < History.Num() && History[Segment].Time < Time) ++Segment;
        const FPose& A = History[Segment - 1];
        const FPose& B = History[Segment];
        const FTransform Weapon = Interpolate(A.Weapon, B.Weapon, FMath::GetRangePct(A.Time, B.Time, Time));
        const float Age = FMath::Clamp((Now - Time) / TrailLifetime, 0.f, 1.f);
        const float Life = 1.f - FMath::SmoothStep(.04f, 1.f, Age);
        const float Onset = FMath::SmoothStep(StartTime, StartTime + .045f, Time);
        for (int32 Col = 0; Col < TrailColumns; ++Col)
        {
            const float Across = float(Col) / (TrailColumns - 1);
            const float U = FMath::Lerp(.62f * Age * Age, 1.f, Across);
            const int32 I = Row * TrailColumns + Col;
            Vertices[I] = Weapon.TransformPosition(EdgeAt(U)) - Origin;
            // A dark body on light floors, with a narrow amethyst edge that reads over dark scenery.
            const float Rim = FMath::Exp(-FMath::Square((Across - .87f) / .095f));
            const float Accent = FMath::Exp(-FMath::Square((Across - .68f) / .045f)) * .3f;
            const float Feather = FMath::SmoothStep(0.f, .20f, Across) * (1.f - FMath::SmoothStep(.94f, 1.f, Across));
            Colors[I] = FMath::Lerp(FLinearColor(.055f,.009f,.14f), FLinearColor(.62f,.29f,1.f), Rim + Accent);
            Colors[I].A = Onset * Life * Feather * (.50f + .40f * Rim);
        }
    }
    if (!GetProcMeshSection(0) || GetProcMeshSection(0)->ProcVertexBuffer.IsEmpty())
    {
        TArray<int32> Indices;
        Indices.Reserve((TrailRows - 1) * (TrailColumns - 1) * 6);
        for (int32 Row = 1; Row < TrailRows; ++Row)
        {
            for (int32 Col = 1; Col < TrailColumns; ++Col)
            {
                const int32 I = Row * TrailColumns + Col;
                Indices.Append({I - TrailColumns - 1, I - TrailColumns, I, I - TrailColumns - 1, I, I - 1});
            }
        }
        CreateMeshSection_LinearColor(0, Vertices, Indices, {}, {}, Colors, {}, false);
    }
    else
    {
        UpdateMeshSection_LinearColor(0, Vertices, {}, {}, Colors, {}, false);
    }
    SetVisibility(true);
}

void UWHLichReaperTrail::DrawGather(float Position,const FTransform& Weapon)
{
    constexpr int32 Strands=6, Steps=12;
    const float Power=FMath::Clamp(Position/StartTime,0.f,1.f);
    TArray<FVector> V;
    TArray<FLinearColor> C;
    TArray<int32> I;
    for (int32 S=0; S<Strands; ++S)
    {
        const float Phase=FMath::Frac(Position*1.7f+float(S)/Strands);
        const float Span=(S%2 ? 1.f : -1.f)*(.5f+S/2)/(Strands/2);
        const FVector3f Section=BladeSection(Span);
        const FVector Tip=Weapon.TransformPosition(FVector(Section.X,-.47f,Section.Y))-GetComponentLocation();
        for (int32 J=0; J<=Steps; ++J)
        {
            const float U=float(J)/Steps;
            const float T=FMath::Clamp(Phase-.24f*(1.f-U),0.f,1.f);
            const float Angle=S*2.4f+T*3.8f;
            const FVector Radial(FMath::Cos(Angle),FMath::Sin(Angle),.45f*FMath::Sin(Angle*1.7f));
            const FVector Center=Tip+Radial*((1.f-T)*68.f);
            const FVector Width=FVector::UpVector*(1.f+Power*2.6f)*FMath::Sin(PI*U);
            V.Add(Center-Width); V.Add(Center+Width);
            FLinearColor Color(.48f+.45f*T,.09f+.28f*T,1.f,FMath::Sin(PI*U)*FMath::SmoothStep(0.f,.14f,Position));
            C.Add(Color); C.Add(Color);
            const int32 K=V.Num()-2;
            if (J) I.Append({K-2,K-1,K+1,K-2,K+1,K});
        }
    }
    if (!GetProcMeshSection(1) || GetProcMeshSection(1)->ProcVertexBuffer.IsEmpty())
    {
        SetMaterial(1,GetMaterial(0));
        CreateMeshSection_LinearColor(1,V,I,{}, {},C,{},false);
    }
    else UpdateMeshSection_LinearColor(1,V,{}, {},C,{});
    SetVisibility(true);
}

void UWHLichReaperTrail::ReleaseCrescent()
{
    ReleaseTime=0.f;
    if (GetProcMeshSection(2)) ClearMeshSection(2);
}

void UWHLichReaperTrail::UpdateHeldCrescent(float Position, const FTransform& Weapon)
{
    if (ReleaseTime<=0.f) return;
    if (Position>=ReleaseTime) { ReleaseCrescent(); return; }
    constexpr float HoldStart=36.f/60.f, HoldEnd=67.f/60.f;
    if (Position<=HoldStart) return;
    // Paint from heel to tip first. Keep the heel seated as the edge extends.
    const float Coat=FMath::SmoothStep(HoldStart,HoldStart+.24f,Position);
    const float Growth=FMath::SmoothStep(HoldStart+.14f,HoldEnd,Position);
    const float Peel=FMath::SmoothStep(StartTime+.05f,ReleaseTime,Position);
    const FVector Origin=GetComponentLocation();
    const FVector Hub(0,-.47,40.6);
    const FVector Forward=GetOwner()->GetActorQuat().RotateVector(LocalDirection).GetSafeNormal2D();
    const FVector Nose=AWHReaperGreatCrescent::ReleaseLeadingEdge(Weapon.TransformPosition(Hub),Forward);
    const FVector Right=FVector::CrossProduct(FVector::UpVector,Forward);
    constexpr int32 Segments=64, Sides=8;
    TArray<FVector> Points;
    TArray<FLinearColor> Tints;
    Points.Reserve((Segments+1)*Sides);
    Tints.Reserve((Segments+1)*Sides);
    for (int32 Row=0; Row<=Segments; ++Row)
    {
        const float U=float(Row)/Segments;
        const float Along=(2.f*U-1.f)*Coat;
        const FVector3f Section=BladeSection(Along);
        const float Taper=FMath::Pow(FMath::Max(.001f,FMath::Sin(PI*U)),.9f);
        const float Angle=FMath::DegreesToRadians(FMath::Lerp(-142.5f,142.5f,U));
        const FVector Radial=Forward*FMath::Cos(Angle)+Right*FMath::Sin(Angle);
        for (int32 Side=0;Side<Sides;++Side)
        {
            const float Ring=2.f*PI*Side/Sides;
            const float Depth=.5f*(1.f-FMath::Cos(Ring));
            const float Thickness=FMath::Clamp((Section.Z-Section.Y)*.25f,0.f,1.f);
            const FVector Surface(Section.X,Hub.Y+Thickness*FMath::Sin(Ring),FMath::Lerp(Section.Y,Section.Z,Depth));
            const FVector Skin=Weapon.TransformPosition(Hub+(Surface-Hub)*(1.f+1.15f*Growth));
            const FVector Flying=Nose-Forward*AWHReaperGreatCrescent::Radius
                +Radial*(AWHReaperGreatCrescent::Radius-139.f*AWHReaperGreatCrescent::VisualScale*Taper*Depth)
                +FVector::UpVector*(30.f*AWHReaperGreatCrescent::VisualScale*Taper*FMath::Sin(Ring));
            Points.Add(FMath::Lerp(Skin,Flying,Peel)-Origin);
            const float Shine=(1.f-Depth)*(.84f+.16f*FMath::Cos(16.f*Along-19.f*Position));
            FLinearColor Tint=FMath::Lerp(FLinearColor(.13f,.014f,.30f),FLinearColor(.96f,.42f,1.4f),Shine);
            Tint.A=Coat*(.60f+.32f*Shine);
            Tints.Add(Tint);
        }
    }
    if (!GetProcMeshSection(2) || GetProcMeshSection(2)->ProcVertexBuffer.IsEmpty())
    {
        TArray<int32> Indices;
        for (int32 Row=0;Row<Segments;++Row)
            for (int32 Side=0;Side<Sides;++Side)
            {
                const int32 A=Row*Sides+Side, B=Row*Sides+(Side+1)%Sides;
                Indices.Append({A,B,A+Sides,B,B+Sides,A+Sides});
            }
        CreateMeshSection_LinearColor(2,Points,Indices,{}, {},Tints,{},false);
    }
    else UpdateMeshSection_LinearColor(2,Points,{}, {},Tints,{},false);
    SetVisibility(true);
}
