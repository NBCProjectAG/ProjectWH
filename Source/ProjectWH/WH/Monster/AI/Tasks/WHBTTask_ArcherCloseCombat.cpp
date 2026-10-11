#include "WHBTTask_ArcherCloseCombat.h"

#include "AIController.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"
#include "GameFramework/RootMotionSource.h"
#include "Curves/CurveFloat.h"
#include "WH/Monster/WHMonsterCharacterBase.h"

UWHBTTask_ArcherCloseCombat::UWHBTTask_ArcherCloseCombat()
{
    NodeName = TEXT("Archer Close Combat");
}

EBTNodeResult::Type UWHBTTask_ArcherCloseCombat::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    // One roll per execution, never per tick. The node is instanced per monster.
    bRetreating = false;
    if (OwnerComp.GetWorld()->GetTimeSeconds() >= NextRetreatTime
        && FMath::FRand() < FMath::Clamp(RetreatChance, 0.f, 1.f)
        && TryRetreat(OwnerComp))
    {
        return EBTNodeResult::InProgress;
    }
    return Super::ExecuteTask(OwnerComp, NodeMemory);
}

bool UWHBTTask_ArcherCloseCombat::TryRetreat(UBehaviorTreeComponent& OwnerComp)
{
    AAIController* AI = OwnerComp.GetAIOwner();
    AWHMonsterCharacterBase* Monster = AI ? Cast<AWHMonsterCharacterBase>(AI->GetPawn()) : nullptr;
    UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent();
    AActor* Target = BB ? Cast<AActor>(BB->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
    if (!IsValid(Monster) || !Monster->HasAuthority() || Monster->IsDead() || !IsValid(Target)) { return false; }
    UCharacterMovementComponent* Movement = Monster->GetCharacterMovement();
    UAbilitySystemComponent* ASC = Monster->GetAbilitySystemComponent();
    if (!Movement || !Movement->IsMovingOnGround()
        || (ASC && (ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking")))
            || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Staggered")))))) { return false; }

    if (!RetreatMontage || RetreatMontage->SlotAnimTracks.IsEmpty()
        || RetreatMontage->SlotAnimTracks[0].AnimTrack.AnimSegments.Num() != 1) { return false; }
    float SequenceTime = 0.f;
    const UAnimSequenceBase* Sequence = RetreatMontage->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimationData(0.f, SequenceTime);
    const FName TravelCurve(TEXT("WH_BackstepDistance"));
    if (!Sequence || !Sequence->HasCurveData(TravelCurve)) { return false; }
    const float ClipLength = Sequence->GetPlayLength();
    const float TravelDistance = Sequence->EvaluateCurveData(TravelCurve, FAnimExtractContext(static_cast<double>(ClipLength)));
    if (!FMath::IsFinite(TravelDistance) || TravelDistance <= 1.f) { return false; }
    const float Duration = RetreatMontage->GetPlayLength()
        / FMath::Max(0.1f, RetreatPlayRate * RetreatMontage->RateScale);

    const FVector Start = Monster->GetActorLocation();
    FVector Away = Start - Target->GetActorLocation();
    Away.Z = 0.f;
    if (Away.SizeSquared() > FMath::Square(TriggerDistance) || !Away.Normalize()) { return false; }
    UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(OwnerComp.GetWorld());
    if (!Nav) { return false; }
    FNavLocation Projected;
    if (!Nav->ProjectPointToNavigation(Start + Away * TravelDistance, Projected,
        FVector(40.f, 40.f, 100.f), &Movement->GetNavAgentPropertiesRef())) { return false; }
    const FVector Goal = Projected.Location;
    FVector NavHit;
    if (FVector::DistSquared2D(Start, Goal) < FMath::Square(TravelDistance * 0.95f)
        || UNavigationSystemV1::NavigationRaycast(Monster, Start, Goal, NavHit, nullptr, AI)) { return false; }

    // Also reject physical obstacles that have not yet changed the navmesh.
    FCollisionQueryParams Params(SCENE_QUERY_STAT(ArcherRetreat), false, Monster);
    const UCapsuleComponent* Capsule = Monster->GetCapsuleComponent();
    const FVector SweepEnd(Goal.X, Goal.Y, Start.Z);
    if (OwnerComp.GetWorld()->SweepTestByProfile(Start, SweepEnd, FQuat::Identity,
        Capsule->GetCollisionProfileName(), FCollisionShape::MakeCapsule(
            Capsule->GetScaledCapsuleRadius(), FMath::Max(Capsule->GetScaledCapsuleRadius(),
                Capsule->GetScaledCapsuleHalfHeight() - 3.f)), Params)) { return false; }

    // The clip's pelvis is also its skeleton root. Extract only authored horizontal
    // travel; retain pelvis tilt, height and head/neck correction in the pose.
    RetreatTimeCurve = NewObject<UCurveFloat>(this);
    constexpr int32 Samples = 120;
    for (int32 Index = 0; Index <= Samples; ++Index)
    {
        const float Fraction = static_cast<float>(Index) / Samples;
        const float Distance = Sequence->EvaluateCurveData(TravelCurve,
            FAnimExtractContext(static_cast<double>(Fraction * ClipLength)));
        const FKeyHandle Key = RetreatTimeCurve->FloatCurve.AddKey(Fraction, Distance / TravelDistance);
        RetreatTimeCurve->FloatCurve.SetKeyInterpMode(Key, RCIM_Linear);
    }
    bSavedOrientToMovement = Movement->bOrientRotationToMovement;
    bSavedControllerRotation = Movement->bUseControllerDesiredRotation;
    bSavedPawnControllerYaw = Monster->bUseControllerRotationYaw;
    Movement->bOrientRotationToMovement = false;
    Movement->bUseControllerDesiredRotation = false;
    Monster->bUseControllerRotationYaw = false;
    AI->StopMovement();
    Movement->StopMovementImmediately();
    Monster->SetActorRotation((-Away).Rotation());

    bRetreating = true;
    RetreatingMonster = Monster;
    RetreatTarget = Target;
    RetreatStart = Start;
    RetreatGoal = Start + Away * TravelDistance;
    RetreatEndTime = OwnerComp.GetWorld()->GetTimeSeconds() + Duration;
    NextRetreatTime = RetreatEndTime + RetreatCooldown;
    if (Monster->PlayAnimMontage(RetreatMontage, RetreatPlayRate) <= 0.f)
    {
        StopRetreat(OwnerComp);
        return false;
    }
    TSharedPtr<FRootMotionSource_MoveToDynamicForce> Motion = MakeShared<FRootMotionSource_MoveToDynamicForce>();
    Motion->InstanceName = TEXT("ArcherBackstep");
    Motion->Priority = 1000;
    Motion->AccumulateMode = ERootMotionAccumulateMode::Override;
    Motion->Duration = Duration;
    Motion->StartLocation = Start;
    Motion->InitialTargetLocation = RetreatGoal;
    Motion->TargetLocation = RetreatGoal;
    Motion->TimeMappingCurve = RetreatTimeCurve;
    Motion->bRestrictSpeedToExpected = true;
    Motion->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
    Motion->FinishVelocityParams.SetVelocity = FVector::ZeroVector;
    RetreatMotionID = Movement->ApplyRootMotionSource(Motion);
    UE_LOG(LogTemp, Log, TEXT("[ArcherRetreat] %s animation-driven root motion, distance=%.1f duration=%.2f"),
        *Monster->GetName(), TravelDistance, Duration);
    return true;
}

void UWHBTTask_ArcherCloseCombat::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
    if (!bRetreating) { Super::TickTask(OwnerComp, NodeMemory, DeltaSeconds); return; }
    AWHMonsterCharacterBase* Monster = RetreatingMonster.Get();
    AAIController* AI = OwnerComp.GetAIOwner();
    UAbilitySystemComponent* ASC = Monster ? Monster->GetAbilitySystemComponent() : nullptr;
    if (!Monster || Monster->IsDead() || !AI || !RetreatTarget.IsValid()
        || OwnerComp.GetBlackboardComponent()->GetValueAsObject(TEXT("TargetActor")) != RetreatTarget.Get()
        || (ASC && ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Staggered")))))
    {
        StopRetreat(OwnerComp);
        FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
        return;
    }
    // No path-following rotation: face the player even though travel is backward.
    FVector ToTarget = RetreatTarget->GetActorLocation() - Monster->GetActorLocation();
    ToTarget.Z = 0.f;
    if (!ToTarget.IsNearlyZero())
    {
        Monster->SetActorRotation(FMath::RInterpConstantTo(Monster->GetActorRotation(),
            ToTarget.Rotation(), DeltaSeconds, 540.f));
    }
    const UAnimInstance* Anim = Monster->GetMesh()->GetAnimInstance();
    const bool bAnimationActive = Anim && Anim->Montage_IsActive(RetreatMontage);
    const double Now = OwnerComp.GetWorld()->GetTimeSeconds();
    if (!bAnimationActive || Now >= RetreatEndTime + 0.05f)
    {
        const bool bCompleted = Now >= RetreatEndTime - 0.1f;
        StopRetreat(OwnerComp);
        FinishLatentTask(OwnerComp, bCompleted ? EBTNodeResult::Succeeded : EBTNodeResult::Failed);
    }
}

void UWHBTTask_ArcherCloseCombat::StopRetreat(UBehaviorTreeComponent& OwnerComp)
{
    if (!bRetreating) { return; }
    bRetreating = false;
    if (AAIController* AI = OwnerComp.GetAIOwner()) { AI->StopMovement(); }
    if (AWHMonsterCharacterBase* Monster = RetreatingMonster.Get())
    {
        UCharacterMovementComponent* Movement = Monster->GetCharacterMovement();
        if (RetreatMotionID) { Movement->RemoveRootMotionSourceByID(RetreatMotionID); }
        Movement->StopMovementImmediately();
        Monster->bUseControllerRotationYaw = bSavedPawnControllerYaw;
        Movement->bOrientRotationToMovement = bSavedOrientToMovement;
        Movement->bUseControllerDesiredRotation = bSavedControllerRotation;
        if (RetreatMontage && Monster->GetCurrentMontage() == RetreatMontage) { Monster->StopAnimMontage(RetreatMontage); }
    }
    RetreatMotionID = 0;
    RetreatTimeCurve = nullptr;
    RetreatingMonster.Reset();
    RetreatTarget.Reset();
}

EBTNodeResult::Type UWHBTTask_ArcherCloseCombat::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    if (!bRetreating) { return Super::AbortTask(OwnerComp, NodeMemory); }
    StopRetreat(OwnerComp);
    return EBTNodeResult::Aborted;
}
