#include "WHLichScythe.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "WHLichOrb.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/DecalComponent.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/PCG/RoomTraps/WHTrapDamageEffect.h"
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

UWHLichScythe::UWHLichScythe()
{
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> WindMaterial(TEXT("/Game/WH/Monster/VFX/Lich/M_LichOrbWind.M_LichOrbWind"));
    TrailMaterial = WindMaterial.Object;
    static ConstructorHelpers::FObjectFinder<USoundBase> Swing(TEXT("/Game/WH/Monster/Audio/Lich/SW_LichScytheSwing"));
    static ConstructorHelpers::FObjectFinder<USoundAttenuation> Attenuation(TEXT("/Game/WH/Monster/Audio/Lich/ATT_LichScytheSwing"));
    SwingSound = Swing.Object;
    SwingAttenuation = Attenuation.Object;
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
    StrikeCount = AI && AI->UsesEmpoweredOrb() ? 3 : 1;
    Cast.Strike = 0;
    ComboTarget = Target;
    ReadyAt = Clock() + Cooldown;
    BeginStrike(*Target);
    return true;
}

void UWHLichScythe::BeginStrike(APawn& Target)
{
    ++Cast.Strike;
    Cast.Start = Clock();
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
    Struck.Reset();
    LastPhase = 0.f;
    Spells->PlayCast(Motion, Motion->GetPlayLength() / (CurrentWarning() + Sweep + Recovery));
    Refresh();
    GetOwner()->ForceNetUpdate();
}

void UWHLichScythe::Refresh()
{
    const bool Active=IsSkillRunning_Implementation();
    SetComponentTickEnabled(Active);
    if (GroundWarning) GroundWarning->SetVisibility(false);
    if (Active && GetNetMode()!=NM_DedicatedServer && Clock()-Cast.Start < CurrentWarning()+Sweep) ShowGroundWarning();
    if (!Active && Trail) { Trail->DestroyComponent(); Trail = nullptr; }
    if (!Active && Blade) {Blade->DestroyComponent(); Blade=nullptr;}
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
        auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(P);
        if (!ASC || FWHCombatStatics::IsInvulnerable(ASC) || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"))) || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) continue;
        auto Context=ASC->MakeEffectContext(); Context.AddInstigator(GetOwner(),GetOwner());
        FGameplayEffectSpec Spec(GetDefault<UWHTrapDamageEffect>(),Context,1.f);
        Spec.SetSetByCallerMagnitude(FGameplayTag::RequestGameplayTag(TEXT("Data.Trap.Damage")),Damage);
        ASC->ApplyGameplayEffectSpecToSelf(Spec);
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
    const float Phase=FMath::SmoothStep(0.f,Sweep,Age-Windup);
    if (Authority && Age>=Windup && LastPhase<1.f) {HitSweep(LastPhase,Phase); LastPhase=Phase;}
    const float Growth=FMath::SmoothStep(0.f,.68f*Windup,Age)*(1.f-FMath::SmoothStep(0.f,.22f,Age-Windup-Sweep));
    if (GetNetMode()!=NM_DedicatedServer)
    {
        DrawTrail(Age - Windup);
        if (Growth>KINDA_SMALL_NUMBER) DrawBlade(Phase,Growth);
        else if (Blade) Blade->SetVisibility(false);
        if (SwingSound && Blade && Age >= Windup && Age < Windup + Sweep && LastAudibleStrike != Cast.Start)
        {
            LastAudibleStrike = Cast.Start;
            UGameplayStatics::SpawnSoundAttached(SwingSound, Blade, NAME_None, CuttingBladePoint(.55f, 1.f),
                EAttachLocation::KeepRelativeOffset, true, 1.f, 1.f, Age - Windup, SwingAttenuation);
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
    else if (Age >= Windup + Sweep + Recovery) CancelSkill_Implementation();
}

void UWHLichScythe::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHLichScythe,Cast);
}












