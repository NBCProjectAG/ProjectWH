#include "WHLichPhaseOneWalk.h"
#include "WHLichWalkAnimInstance.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "Net/UnrealNetwork.h"

UWHLichPhaseOneWalk::UWHLichPhaseOneWalk()
{
    PrimaryComponentTick.bCanEverTick = true;
    SetIsReplicatedByDefault(true);
}

void UWHLichPhaseOneWalk::BeginPlay()
{
    Super::BeginPlay();
    Body = GetOwner()->FindComponentByClass<USkeletalMeshComponent>();
    if (!Body) return;
    Body->AddTickPrerequisiteComponent(this);
    if (GetNetMode() == NM_DedicatedServer || Body->GetBoneIndex(TEXT("pendant_l")) == INDEX_NONE) return;

    // Monster BeginPlay configures mesh collision after component BeginPlay.
    GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
    {
        const auto* Monster = Cast<AWHMonsterCharacterBase>(GetOwner());
        if (!IsValid(Body) || (Monster && Monster->IsDead())) return;
        for (const FName Bone : { FName(TEXT("pendant_l")), FName(TEXT("pendant_r")) })
        {
            Body->SetAllBodiesBelowSimulatePhysics(Bone, true, true);
            Body->SetAllBodiesBelowPhysicsBlendWeight(Bone, 1.f, false, true);
        }
    }));
}

void UWHLichPhaseOneWalk::RequestWalkVelocity(FVector Velocity)
{
    if (!GetOwner()->HasAuthority() || !Body) return;
    Velocity.Z = 0;
    const FVector Local = Body->GetComponentTransform().InverseTransformVectorNoScale(Velocity);
    const bool bNeedsCarry = !Velocity.IsNearlyZero() && Local.Y <= FMath::Abs(Local.X);
    if (!bNeedsCarry) bPreparing = false;
    else if (DesiredVelocity.IsNearlyZero()) bPreparing = true;
    if (bNeedsCarry != bCarry) GetOwner()->ForceNetUpdate();
    bCarry = bNeedsCarry;
    DesiredVelocity = Velocity;
}

float UWHLichPhaseOneWalk::GetCarryWeight() const
{
    return FMath::SmoothStep(0.f,1.f,CarryProgress);
}

namespace
{
void DropStaff(AActor& Owner, USkeletalMeshComponent& Body)
{
    TInlineComponentArray<UStaticMeshComponent*> Props(&Owner);
    for (auto* Prop : Props)
    {
        if (Prop->GetAttachParent()!=&Body || Prop->GetAttachSocketName()!=TEXT("hand_l") || !Prop->GetStaticMesh()) continue;
        const auto Bounds=Prop->GetStaticMesh()->GetBoundingBox();
        const auto World=Prop->GetComponentTransform();
        const FVector Butt=World.TransformPosition(FVector(0,Bounds.Min.Y,0));
        const FVector Crown=World.TransformPosition(FVector(0,Bounds.Max.Y,0));
        auto* Rod=NewObject<UCapsuleComponent>(&Owner);
        Owner.AddInstanceComponent(Rod);
        Rod->InitCapsuleSize(4.f,FVector::Dist(Butt,Crown)*.5f);
        Rod->SetWorldLocationAndRotation((Butt+Crown)*.5f,FRotationMatrix::MakeFromZ(Crown-Butt).Rotator());
        Rod->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Rod->SetCollisionObjectType(ECC_PhysicsBody);
        Rod->SetCollisionResponseToAllChannels(ECR_Ignore);
        Rod->SetCollisionResponseToChannel(ECC_WorldStatic,ECR_Block);
        Rod->SetCollisionResponseToChannel(ECC_WorldDynamic,ECR_Block);
        Rod->SetGenerateOverlapEvents(false);
        Rod->RegisterComponent();
        Prop->AttachToComponent(Rod,FAttachmentTransformRules::KeepWorldTransform);
        Rod->SetSimulatePhysics(true);
        Rod->SetLinearDamping(.7f);Rod->SetAngularDamping(1.4f);
        // Release toward the staff side, clear of the falling torso.
        const FVector Out=(Body.GetSocketLocation(TEXT("hand_l"))-Body.GetSocketLocation(TEXT("spine_05"))).GetSafeNormal2D();
        Rod->SetPhysicsAngularVelocityInDegrees(FVector::CrossProduct(FVector::UpVector,Out)*30.f);
        break;
    }
}
}
void UWHLichPhaseOneWalk::TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Tick)
{
    Super::TickComponent(Dt,Type,Tick);
    if (!Body) return;
    if (const auto* Monster=Cast<AWHMonsterCharacterBase>(GetOwner()); Monster && Monster->IsDead())
    {
        DropStaff(*GetOwner(),*Body);
        SetComponentTickEnabled(false);
        return;
    }
    const bool bAuthority = GetOwner()->HasAuthority();
    if (bAuthority && !Cast<UWHLichWalkAnimInstance>(Body->GetAnimInstance()))
        RequestWalkVelocity(FVector::ZeroVector);
    const float Remaining = (1.f-CarryProgress)*.4f;
    CarryProgress = FMath::Clamp(CarryProgress + Dt*(bCarry ? 2.5f : -2.5f),0.f,1.f);
    if (!bAuthority || DesiredVelocity.IsNearlyZero()) return;
    if (bPreparing)
    {
        if (Dt < Remaining) return;
        Dt -= Remaining;
        bPreparing = false;
    }
    GetOwner()->AddActorWorldOffset(DesiredVelocity*Dt,true);
}

void UWHLichPhaseOneWalk::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHLichPhaseOneWalk,bCarry);
}
