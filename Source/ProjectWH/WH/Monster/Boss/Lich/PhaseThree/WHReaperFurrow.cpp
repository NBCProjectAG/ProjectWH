#include "WHReaperFurrow.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

AWHReaperFurrow::AWHReaperFurrow()
{
    PrimaryActorTick.bCanEverTick = true;
    Cut = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Furrow"));
    SetRootComponent(Cut);
    Cut->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Cut->SetCanEverAffectNavigation(false);
    Cut->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Earth(TEXT("/Game/WH/Monster/VFX/Lich/CrescentWave/M_ReaperFurrow"));
    Cut->SetMaterial(0, Earth.Object);
    Dust = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ThrownEarth"));
    Dust->SetupAttachment(Cut);
    Dust->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Dust->SetGenerateOverlapEvents(false);
    Dust->SetCanEverAffectNavigation(false);
    Dust->SetCastShadow(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Card(TEXT("/Engine/BasicShapes/Plane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Cloud(TEXT("/Game/WH/Monster/VFX/Lich/CrescentWave/M_ReaperThrownEarth"));
    Dust->SetStaticMesh(Card.Object);
    Dust->SetMaterial(0, Cloud.Object);
    Dust->SetNumCustomDataFloats(1);
}

void AWHReaperFurrow::AddContact(FVector Point, FVector Normal, FVector Travel)
{
    Point -= GetActorLocation();
    const FVector Delta = Point - LastContact;
    if (bConnected && Delta.SizeSquared() < FMath::Square(20.f)) return;
    if (Delta.SizeSquared() > FMath::Square(220.f)) BreakStrip();
    const FVector Start = LastContact;
    const int32 Steps = bConnected ? FMath::CeilToInt(Delta.Size()/34.f) : 1;
    for (int32 Step=1; Step<=Steps; ++Step)
        AppendRow(FMath::Lerp(Start,Point,float(Step)/Steps),Normal,Travel);
    LastContact = Point;
    LastTime = GetWorld()->GetTimeSeconds();
    SetLifeSpan(3.3f);
    Cut->CreateMeshSection_LinearColor(0, Vertices, Faces, {}, {}, Colors, {}, false);
    if (!Ink) Ink = Cut->CreateDynamicMaterialInstance(0);
}

void AWHReaperFurrow::AppendRow(FVector Point, FVector Normal, FVector Travel)
{
    const FVector Side = FVector::CrossProduct(Normal,Travel).GetSafeNormal();
    const int32 Base = Vertices.Num();
    // Sample in world space so each bank breaks away independently along the cut.
    const FVector World = Point + GetActorLocation();
    const FVector2D XY(World.X, World.Y);
    const float LeftBreak = FMath::PerlinNoise2D(XY / 94.f);
    const float RightBreak = FMath::PerlinNoise2D(XY / 117.f + FVector2D(73,91));
    const float Left = 26.f + 27.f*LeftBreak + FMath::FRandRange(-7.f,9.f);
    const float Right = 25.f + 29.f*RightBreak + FMath::FRandRange(-7.f,9.f);
    const float Seam = 9.f*FMath::PerlinNoise2D(XY / 63.f);
    const float Offsets[] = {-1.65f*Left,-Left,-.39f*Left,Seam,.42f*Right,Right,1.7f*Right};
    const float Heights[] = {1.f,8.f+Left*.21f,3.f,1.f,3.f,7.f+Right*.25f,1.f};
    const float Silt = FMath::Clamp(.55f + .8f*LeftBreak + FMath::FRandRange(-.18f,.18f),.2f,1.f);
    const FLinearColor Shades[] = {{.22,.15,.085,0},{.24,.16,.088,.81},{.11,.064,.031,.80},
        {.064f*Silt,.039f*Silt,.022f*Silt,.66f+.20f*Silt},{.096,.06,.029,.8},{.27,.18,.094,.86},{.21,.14,.081,0}};
    for (int32 I=0; I<7; ++I)
    {
        Vertices.Add(Point+Side*Offsets[I]+Normal*Heights[I]);
        Colors.Add(Shades[I]);
        if (bConnected && I>0)
        {
            const int32 N=Base+I;
            Faces.Append({N-8,N-7,N,N-8,N,N-1});
        }
    }
    bConnected=true;
    for (float Sign : {-1.f,1.f})
    {
        const FVector Velocity=Side*Sign*FMath::FRandRange(210.f,350.f)+Normal*FMath::FRandRange(115.f,205.f)-Travel*FMath::FRandRange(20.f,70.f);
        Grains.Add({Point+Normal*5.f+Side*Sign*4.f,Velocity,float(GetWorld()->GetTimeSeconds()),FMath::FRandRange(.8f,1.24f)});
    }
}

void AWHReaperFurrow::Tick(float Delta)
{
    Super::Tick(Delta);
    const float Now=GetWorld()->GetTimeSeconds();
    if (Ink) Ink->SetScalarParameterValue(TEXT("Opacity"),1.f-FMath::SmoothStep(1.9f,3.25f,Now-LastTime));
    if (Grains.IsEmpty() && Dust->GetInstanceCount()==0) return;
    Grains.RemoveAllSwap([Now](const FGrain& P){return Now-P.Born>=.68f;});
    const auto* Camera=UGameplayStatics::GetPlayerCameraManager(this,0);
    const FVector Eye=Camera ? Camera->GetCameraLocation()-GetActorLocation() : FVector(0,0,1000);
    for (int32 I=0; I<Grains.Num(); ++I)
    {
        const auto& P=Grains[I];
        const float T=Now-P.Born, Age=T/.68f;
        const FVector Pos=P.Point+P.Velocity*T+FVector::DownVector*(162.f*T*T);
        const float Scale=P.Size*(.38f+Age*.95f);
        const FTransform Pose(FRotationMatrix::MakeFromZ((Eye-Pos).GetSafeNormal()+FVector::UpVector*.55f).ToQuat(),Pos,FVector(Scale,Scale*.75f,1));
        if (I>=Dust->GetInstanceCount()) Dust->AddInstance(Pose);
        else Dust->UpdateInstanceTransform(I,Pose,false,false,true);
        Dust->SetCustomDataValue(I,0,Age,false);
    }
    for (int32 I=Dust->GetInstanceCount()-1; I>=Grains.Num(); --I) Dust->RemoveInstance(I);
    Dust->MarkRenderStateDirty();
}
