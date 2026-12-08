#include "WHLichCocoon.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "WH/Monster/WHMonsterCharacterBase.h"

namespace
{
    constexpr int32 FlameCount = 21;
    float Ease(float A, float B, float Time)
    {
        return FMath::SmoothStep(A, B, Time);
    }
}

AWHLichCocoon::AWHLichCocoon()
{
    PrimaryActorTick.bCanEverTick = true;
    Flames = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SoulFire"));
    SetRootComponent(Flames);
    Flames->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Flames->SetGenerateOverlapEvents(false);
    Flames->SetCanEverAffectNavigation(false);
    Flames->SetCastShadow(false);
    Flames->bDisallowNanite = true;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Game/WH/Monster/VFX/Lich/RoyalSeal/SM_SealFire/StaticMeshes/SM_SealFire"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Game/WH/Monster/VFX/Lich/Rebirth/M_LichRebirthFire"));
    Flames->SetStaticMesh(Mesh.Object);
    Flames->SetMaterial(0, Material.Object);
}

void AWHLichCocoon::Start(AActor& Boss, float Height, float InitialAge)
{
    Flames->CreateDynamicMaterialInstance(0);
    BodyHeight = Height;
    Age = InitialAge;
    AttachToActor(&Boss, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    for (int32 I = 0; I < FlameCount; ++I)
    {
        Flames->AddInstance(FTransform::Identity);
    }
    // Measure the full mantle at the mesh swap. The fire mesh pivot is at its foot.
    Age = RevealTime - .35f;
    UpdateFlames();
    FBox PeakBounds(ForceInit);
    if (const UStaticMesh* Mesh = Flames->GetStaticMesh())
    {
        for (int32 I = 0; I < FlameCount; ++I)
        {
            FTransform Local;
            Flames->GetInstanceTransform(I, Local);
            PeakBounds += Mesh->GetBoundingBox().TransformBy(Local);
        }
    }
    const auto* Monster = Cast<AWHMonsterCharacterBase>(&Boss);
    const FVector Center = Monster && Monster->GetMesh()
        ? Monster->GetMesh()->Bounds.Origin : Boss.GetActorLocation();
    SetActorScale3D(FVector(2.f));
    // Align the base of the fully grown mantle with the hovering hem.
    FVector Hem = Center;
    if (Monster)
        Hem.Z = Boss.GetActorLocation().Z - Monster->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - .15f * Height;
    FVector FlameAnchor = PeakBounds.IsValid ? PeakBounds.GetCenter() : FVector::ZeroVector;
    if (PeakBounds.IsValid) FlameAnchor.Z = PeakBounds.Min.Z;
    const FVector FlameCenterOffset = PeakBounds.IsValid
        ? GetActorTransform().TransformVector(FlameAnchor) : FVector::ZeroVector;
    SetActorLocation(Hem - FlameCenterOffset);
    Age = InitialAge;
    UpdateFlames();
}

void AWHLichCocoon::UpdateFlames()
{
    if (auto* Material = Cast<UMaterialInstanceDynamic>(Flames->GetMaterial(0)))
        Material->SetScalarParameterValue(TEXT("BurnAway"), Ease(RevealTime - .30f, Duration - .12f, Age));
    for (int32 I = 0; I < FlameCount; ++I)
    {
        const float Seed = I * 2.39996f;
        const float Offset = FMath::Frac(I * .618034f);
        const float Ignition = Ease(.48f * Offset, .89f + .1f * Offset, Age);
        const float Lift = Ease(RevealTime - .30f + Offset * .4f, RevealTime + .65f + Offset * .45f, Age);
        
        const float Angle = Seed + Lift * .08f;
        const FVector Radial(FMath::Cos(Angle), FMath::Sin(Angle), 0);
        const float Ring = I == 0 ? 0.f : (.19f + .22f * Offset);
        const float Foot = -.56f + Lift * (.12f + .08f * Offset);
        const FVector Position = BodyHeight * (Radial * (Ring * Ignition + Lift * .045f) + FVector::UpVector * Foot);
        const float Breath = 1.f + .046f * FMath::Sin(6.f * Age + Seed);
        const float Width = BodyHeight * (1.10f + .36f * Offset) * Ignition;
        const float Height = BodyHeight * (1.65f + .38f * Offset) * Ignition * Breath;
        const FVector Scale = FVector(Width, Width, Height) * .01f;
        Flames->UpdateInstanceTransform(I, FTransform(FRotator(0, FMath::RadiansToDegrees(Angle), 0), Position, Scale), false, I == FlameCount - 1, true);
    }
}

void AWHLichCocoon::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Age += DeltaSeconds;
    const auto* Boss = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (Age >= Duration || !IsValid(Boss) || Boss->IsDead())
    {
        Destroy();
        return;
    }
    UpdateFlames();
}






