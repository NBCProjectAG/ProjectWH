


#include "WHBTTask_ApproachTarget.h"
#include "WH/Monster/Ghoul/WHGhoulStalkComponent.h"
#include "WH/Monster/Banshee/WHBansheeBlackOrb.h"

#include "AIController.h"
#include "AITypes.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "Components/CapsuleComponent.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Monster/Ability/WHMonsterMeleeAbility.h"
#include "WH/Monster/AI/WHMonsterAIController.h"

UWHBTTask_ApproachTarget::UWHBTTask_ApproachTarget()
{
    NodeName = TEXT("Approach Target");

    // 몬스터마다 접근 상태 보관
    bCreateNodeInstance = true;
    bNotifyTick = true;
}

EBTNodeResult::Type UWHBTTask_ApproachTarget::ExecuteTask(
    UBehaviorTreeComponent& OwnerComp,
    uint8* NodeMemory)
{
    ApproachTarget.Reset();
    NextRepathTime = 0.0;
    BlockedTime = 0.f;

    AAIController* AI = OwnerComp.GetAIOwner();
    AWHMonsterCharacterBase* Monster = AI
        ? Cast<AWHMonsterCharacterBase>(AI->GetPawn())
        : nullptr;

    UBlackboardComponent* BB =
        OwnerComp.GetBlackboardComponent();

    AActor* Target = BB
        ? Cast<AActor>(BB->GetValueAsObject(TEXT("TargetActor")))
        : nullptr;

    if (!IsValid(Monster) || !Monster->HasAuthority()
        || Monster->IsDead() || !IsValid(Target))
    {
        return EBTNodeResult::Failed;
    }

    if (auto* Stalk = Monster->FindComponentByClass<UWHGhoulStalkComponent>(); Stalk && Stalk->UpdateStalk(AI, Target))
    {
        ApproachTarget = Target;
        LastProgressLocation = Monster->GetActorLocation();
        return EBTNodeResult::InProgress;
    }

    if (auto* Spacing = Monster->FindComponentByClass<UWHBansheeBlackOrbComponent>(); Spacing && Spacing->UpdateCombatSpacing(AI, Target))
    {
        ApproachTarget = Target;
        LastProgressLocation = Monster->GetActorLocation();
        return EBTNodeResult::InProgress;
    }

    const TSubclassOf<UWHMonsterMeleeAbility> AbilityClass =
        Monster->GetMeleeAbilityClass();

    const UWHMonsterMeleeAbility* AbilityDefaults =
        AbilityClass.GetDefaultObject();

    // 공격을 아직 연결하지 않은 몬스터도 접근 이동은 할 수 있다.
    // 공격이 있는 몬스터만 기존 사거리 기준으로 접근을 완료한다.
    if (AbilityDefaults && AbilityDefaults->CanStartMeleeAttack(Monster, Target))
    {
        AI->StopMovement();
        Monster->GetCharacterMovement()->StopMovementImmediately();
        return EBTNodeResult::Succeeded;
    }

    ApproachTarget = Target;
    LastProgressLocation = Monster->GetActorLocation();

    RequestApproach(OwnerComp);

    return EBTNodeResult::InProgress;
}

void UWHBTTask_ApproachTarget::TickTask(
    UBehaviorTreeComponent& OwnerComp,
    uint8* NodeMemory,
    float DeltaSeconds)
{
    AAIController* AI = OwnerComp.GetAIOwner();
    AWHMonsterCharacterBase* Monster = AI
        ? Cast<AWHMonsterCharacterBase>(AI->GetPawn())
        : nullptr;

    UBlackboardComponent* BB =
        OwnerComp.GetBlackboardComponent();

    AActor* Target = ApproachTarget.Get();

    // 타깃 변경이나 사망 시 기존 접근 종료
    if (!IsValid(Monster) || !Monster->HasAuthority()
        || Monster->IsDead() || !IsValid(Target)
        || !BB
        || BB->GetValueAsObject(TEXT("TargetActor")) != Target)
    {
        if (AI)
        {
            if (AI->GetPawn()) if (auto* Stalk = AI->GetPawn()->FindComponentByClass<UWHGhoulStalkComponent>()) Stalk->StopStalk(AI);
            AI->StopMovement();
        }

        ApproachTarget.Reset();
        FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
        return;
    }

    if (auto* Stalk = Monster->FindComponentByClass<UWHGhoulStalkComponent>(); Stalk && Stalk->UpdateStalk(AI, Target))
    {
        BlockedTime = 0.f;
        LastProgressLocation = Monster->GetActorLocation();
        NextRepathTime = 0.;
        return;
    }

    if (auto* Spacing = Monster->FindComponentByClass<UWHBansheeBlackOrbComponent>(); Spacing && Spacing->UpdateCombatSpacing(AI, Target))
    {
        // 의도한 거리 대기를 접근 실패로 누적하지 않는다.
        BlockedTime = 0.f;
        LastProgressLocation = Monster->GetActorLocation();
        NextRepathTime = 0.;
        return;
    }

    const TSubclassOf<UWHMonsterMeleeAbility> AbilityClass =
        Monster->GetMeleeAbilityClass();

    const UWHMonsterMeleeAbility* AbilityDefaults =
        AbilityClass.GetDefaultObject();

    if (!AbilityDefaults)
    {
        // 이동만 준비한 몬스터는 캡슐끼리 겹치지 않을 거리에서 기다린다.
        // 태스크를 유지해야 빈 공격을 반복하거나 가만히 있는 것을 경로 막힘으로 판단하지 않는다.
        const ACharacter* TargetCharacter = Cast<ACharacter>(Target);
        const float TargetRadius = TargetCharacter && TargetCharacter->GetCapsuleComponent()
            ? TargetCharacter->GetCapsuleComponent()->GetScaledCapsuleRadius() : 0.f;
        const float StandOff = Monster->GetCapsuleComponent()->GetScaledCapsuleRadius() + TargetRadius + 35.f;
        const float HeightDifference = FMath::Abs(Monster->GetActorLocation().Z - Target->GetActorLocation().Z);
        if (FVector::DistSquared2D(Monster->GetActorLocation(), Target->GetActorLocation()) <= FMath::Square(StandOff)
            && HeightDifference <= Monster->GetCapsuleComponent()->GetScaledCapsuleHalfHeight())
        {
            AI->StopMovement();
            Monster->GetCharacterMovement()->StopMovementImmediately();
            BlockedTime = 0.f;
            LastProgressLocation = Monster->GetActorLocation();
            return;
        }
    }

    // 공격이 연결된 몬스터는 기존 사거리·쿨타임 검사 그대로 사용한다.
    if (AbilityDefaults && AbilityDefaults->CanStartMeleeAttack(Monster, Target))
    {
        AI->StopMovement();
        Monster->GetCharacterMovement()->StopMovementImmediately();

        ApproachTarget.Reset();
        FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
        return;
    }

    // 누적 10cm 이상 이동하면 진전이 있는 것으로 판단
    const FVector CurrentLocation = Monster->GetActorLocation();

    if (FVector::DistSquared(CurrentLocation, LastProgressLocation)
        >= FMath::Square(10.f))
    {
        LastProgressLocation = CurrentLocation;
        BlockedTime = 0.f;
    }
    else
    {
        BlockedTime += DeltaSeconds;
    }

    const float WaitTime =
        FMath::Max(0.1f, Monster->GetUnreachableTargetWaitTime());

    // 정해진 시간 동안 움직이지 못하면 접근 실패
    // 정해진 시간 동안 움직이지 못하면 추격 포기
    if (BlockedTime >= WaitTime)
    {
        // 동료에게 밀려 잠시 멈춘 것과 지형상 접근 불가능한 것을 구분한다.
        // 주변에 동료가 있다는 이유만으로 무한 추격하지 않도록 완전한 경로도 확인한다.
        const float Radius = Monster->GetCapsuleComponent()->GetScaledCapsuleRadius();
        const FVector Forward = (Target->GetActorLocation() - CurrentLocation).GetSafeNormal2D();
        TArray<FOverlapResult> Nearby;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(GoblinCrowdBlock), false, Monster);
        Monster->GetWorld()->OverlapMultiByObjectType(Nearby, CurrentLocation, FQuat::Identity,
            FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(Radius + 120.f), Params);
        bool bAllyInFront = false;
        for (const FOverlapResult& Hit : Nearby)
        {
            const auto* Ally = Cast<AWHMonsterCharacterBase>(Hit.GetActor());
            if (!Ally || Ally->IsDead()) continue;
            const FVector Offset = Ally->GetActorLocation() - CurrentLocation;
            const float Along = FVector::DotProduct(Offset, Forward);
            const float Side = (Offset - Forward * Along).Size2D();
            const float ContactWidth = Radius + Ally->GetCapsuleComponent()->GetScaledCapsuleRadius() + 25.f;
            if (Along >= 0.f && Along <= ContactWidth + 50.f && Side <= ContactWidth)
                bAllyInFront = true;
        }
        if (bAllyInFront)
        {
            const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(
                Monster, CurrentLocation, Target->GetActorLocation(), Monster);
            if (Path && Path->IsValid() && !Path->IsPartial())
            {
                BlockedTime = 0.f;
                LastProgressLocation = CurrentLocation;
                // A full path ignores other pawns. Reissuing it sends the goblin
                // into the same ally. Move clear of the queue before chasing again.
                if (AWHMonsterAIController::IsSharedSightMember(Monster))
                {
                    const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward);
                    const FVector Feet = Monster->GetNavAgentLocation();
                    auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Monster->GetWorld());
                    const float PreferredSide = Monster->GetUniqueID() % 2 ? 1.f : -1.f;
                    for (float Sign : {PreferredSide, -PreferredSide})
                    {
                        FNavLocation Goal;
                        const FVector Desired = Feet + Side * (Sign * (2.f * Radius + 65.f));
                        if (!Nav || !Nav->ProjectPointToNavigation(Desired, Goal, FVector(Radius, Radius, 80.f),
                                &Monster->GetNavAgentPropertiesRef())
                            || FVector::DistSquared2D(Goal.Location, Feet) < FMath::Square(Radius)
                            || AI->MoveToLocation(Goal.Location, 10.f, false, true, false, false, nullptr, false)
                                != EPathFollowingRequestResult::RequestSuccessful)
                            continue;
                        NextRepathTime = Monster->GetWorld()->GetTimeSeconds() + 1.;
                        return;
                    }
                }
                RequestApproach(OwnerComp);
                UE_LOG(LogTemp, Log, TEXT("[MonsterAI] %s crowd blocked; keep chasing %s"),
                    *GetNameSafe(Monster), *GetNameSafe(Target));
                return;
            }
        }
        AI->StopMovement();
        Monster->GetCharacterMovement()->StopMovementImmediately();

        UE_LOG(LogTemp, Log,
            TEXT("[MonsterAI] %s approach timed out: %s"),
            *GetNameSafe(Monster),
            *GetNameSafe(Target));

        ApproachTarget.Reset();

        if (AWHMonsterAIController* MonsterAI =
            Cast<AWHMonsterAIController>(AI))
        {
            MonsterAI->AbandonUnreachableTarget(Target);
        }

        // BB 변경으로 이미 중단된 작업은 다시 종료하지 않음
        if (OwnerComp.GetTaskStatus(this) == EBTTaskStatus::Active)
        {
            FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
        }

        return;
    }

    UWorld* World = Monster->GetWorld();

    // 경로 끝에 도착했거나 막혔으면 주기적으로 재요청
    if (World && World->GetTimeSeconds() >= NextRepathTime)
    {
        if (AI->GetMoveStatus() == EPathFollowingStatus::Idle
            || BlockedTime >= 0.5f)
        {
            RequestApproach(OwnerComp);
        }
    }
}

void UWHBTTask_ApproachTarget::RequestApproach(
    UBehaviorTreeComponent& OwnerComp)
{
    AAIController* AI = OwnerComp.GetAIOwner();
    AActor* Target = ApproachTarget.Get();
    UWorld* World = AI ? AI->GetWorld() : nullptr;

    if (!AI || !IsValid(Target) || !World)
    {
        return;
    }

    // 경로 요청 간격 제한
    NextRepathTime = World->GetTimeSeconds() + 0.5;

    FAIMoveRequest MoveRequest(Target);
    MoveRequest.SetUsePathfinding(true);

    // 목적지까지 못 가더라도 부분 경로 사용
    MoveRequest.SetAllowPartialPath(true);
    MoveRequest.SetRequireNavigableEndLocation(false);

    // NavMesh 밖의 목표 위치도 경로 탐색에 사용
    MoveRequest.SetProjectGoalLocation(false);

    const auto* Monster = Cast<AWHMonsterCharacterBase>(AI->GetPawn());
    const bool bGoblinMelee = Monster && Monster->GetMeleeAbilityClass()
        && AWHMonsterAIController::IsSharedSightMember(Monster);
    MoveRequest.SetAcceptanceRadius(bGoblinMelee ? 0.f : ApproachAcceptanceRadius);
    MoveRequest.SetReachTestIncludesAgentRadius(true);
    MoveRequest.SetReachTestIncludesGoalRadius(true);
    MoveRequest.SetCanStrafe(false);

    AI->MoveTo(MoveRequest);
}

EBTNodeResult::Type UWHBTTask_ApproachTarget::AbortTask(
    UBehaviorTreeComponent& OwnerComp,
    uint8* NodeMemory)
{
    // 다른 행동으로 넘어갈 때 이전 이동 정리
    if (AAIController* AI = OwnerComp.GetAIOwner())
    {
        if (AI->GetPawn()) if (auto* Stalk = AI->GetPawn()->FindComponentByClass<UWHGhoulStalkComponent>()) Stalk->StopStalk(AI);
        AI->StopMovement();
    }

    ApproachTarget.Reset();
    NextRepathTime = 0.0;
    BlockedTime = 0.f;

    return EBTNodeResult::Aborted;
}