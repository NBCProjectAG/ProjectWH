#include "WHLichHoverRetreat.h"
#include "WHLichOrb.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

UWHLichHoverRetreat::UWHLichHoverRetreat()
{
    Range=260.f;
    Cost=.35f;
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.bStartWithTickEnabled=false;
}

bool UWHLichHoverRetreat::FindLanding(APawn* Target,FVector& Goal) const
{
    const auto* Boss=Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Boss || Boss->IsDead() || !IsValid(Target) || !Boss->GetCharacterMovement()->IsMovingOnGround()) return false;
    const FVector Start=Boss->GetActorLocation();
    const FVector Away=Start-Target->GetActorLocation();
    if (Away.SizeSquared()>FMath::Square(Range) || Away.GetSafeNormal2D().IsNearlyZero()) return false;
    const auto* Capsule=Boss->GetCapsuleComponent();
    const float HalfHeight=Capsule->GetScaledCapsuleHalfHeight();
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(LichHoverLanding),false,Boss);
    Goal=Start+Away.GetSafeNormal2D()*Distance;
    FHitResult Floor;
    if (!GetWorld()->LineTraceSingleByProfile(Floor,Goal+FVector::UpVector*Height,Goal-FVector::UpVector*(HalfHeight+45.f),Capsule->GetCollisionProfileName(),Query)
        || !Boss->GetCharacterMovement()->IsWalkable(Floor)) return false;
    Goal.Z=Floor.ImpactPoint.Z+HalfHeight+2.f;
    const FVector Lift=FVector::UpVector*Height;
    return !GetWorld()->SweepTestByProfile(Start+Lift,Goal+Lift,FQuat::Identity,Capsule->GetCollisionProfileName(),Capsule->GetCollisionShape(),Query);
}

bool UWHLichHoverRetreat::CanPlanFor_Implementation(APawn* Target) const
{
    FVector Goal;
    return !IsSkillRunning() && GetWorld()->GetTimeSeconds()>=ReadyAt && FindLanding(Target,Goal);
}

bool UWHLichHoverRetreat::StartSkill_Implementation(APawn* Target)
{
    if (!GetOwner()->HasAuthority() || IsSkillRunning() || GetWorld()->GetTimeSeconds()<ReadyAt || !FindLanding(Target,Destination)) return false;
    Origin=GetOwner()->GetActorLocation();
    Age=0.f;
    ReadyAt=GetWorld()->GetTimeSeconds()+Cooldown;
    auto* Move=CastChecked<ACharacter>(GetOwner())->GetCharacterMovement();
    Move->StopMovementImmediately();
    Move->SetMovementMode(MOVE_Flying);
    SetComponentTickEnabled(true);
    return true;
}

void UWHLichHoverRetreat::TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Fn)
{
    Super::TickComponent(Dt,Type,Fn);
    auto* Boss=CastChecked<AWHMonsterCharacterBase>(GetOwner());
    auto* Spells=Boss->FindComponentByClass<UWHLichOrbCast>();
    if (Boss->IsDead() || (Spells && !Spells->CanChooseSpell()) || !Boss->GetCharacterMovement()->IsFlying())
    {
        CancelSkill_Implementation();
        return;
    }
    Age+=Dt;
    const float T=FMath::Clamp(Age/FMath::Max(.1f,Duration),0.f,1.f);
    const float Drift=FMath::SmoothStep(.08f,.92f,T);
    const float Lift=FMath::SmoothStep(0.f,.32f,T)*(1.f-FMath::SmoothStep(.64f,1.f,T));
    const FVector Next=FMath::Lerp(Origin,Destination,Drift)+FVector::UpVector*(Height*Lift);
    FHitResult Hit;
    Boss->SetActorLocation(Next,true,&Hit);
    if (Hit.bBlockingHit || T>=1.f) CancelSkill_Implementation();
}

void UWHLichHoverRetreat::CancelSkill_Implementation()
{
    SetComponentTickEnabled(false);
    auto* Move=CastChecked<ACharacter>(GetOwner())->GetCharacterMovement();
    if (Move->IsFlying()) Move->SetMovementMode(MOVE_Falling);
}
