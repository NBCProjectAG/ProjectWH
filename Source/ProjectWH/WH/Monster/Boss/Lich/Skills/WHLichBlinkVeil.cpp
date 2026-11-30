#include "WHLichBlinkVeil.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

AWHLichBlinkVeil::AWHLichBlinkVeil()
{
    PrimaryActorTick.bCanEverTick=true;
    Veil=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ManaVeil"));
    SetRootComponent(Veil);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Game/WH/Monster/VFX/Lich/Blink/M_LichBlinkVeil"));
    Veil->SetStaticMesh(Sphere.Object);
    Veil->SetMaterial(0,Material.Object);
    Veil->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Veil->SetGenerateOverlapEvents(false);
    Veil->SetCanEverAffectNavigation(false);
    Veil->SetCastShadow(false);
}
void AWHLichBlinkVeil::Start(bool bArriving)
{
    bArrival=bArriving;
    Ink=Veil->CreateDynamicMaterialInstance(0);
    if (Ink) Ink->SetScalarParameterValue(TEXT("Arrival"),bArrival?1.f:0.f);
    SetLifeSpan(bArrival?.52f:.36f);
    Tick(0.f);
}
void AWHLichBlinkVeil::Tick(float Dt)
{
    Super::Tick(Dt);
    Age+=Dt;
    const float T=FMath::Clamp(Age/(bArrival?.52f:.36f),0.f,1.f);
    const float Open=FMath::SmoothStep(0.f,1.f,bArrival?T:1.f-T);
    const float Aperture=FMath::SmoothStep(0.f,.22f,T)*(1.f-FMath::SmoothStep(.72f,1.f,T));
    const float Width=FMath::Lerp(.12f,1.00f,Aperture);
    SetActorScale3D(FVector(Width,Width,2.55f-.55f*Open));
    if (Ink) Ink->SetScalarParameterValue(TEXT("Progress"),T);
}
