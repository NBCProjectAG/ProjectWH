


#include "WHBTTask_Guard.h"

#include "BehaviorTree/BehaviorTreeComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Monster/AI/WHMonsterAIController.h"
#include "BehaviorTree/BlackboardComponent.h"

UWHBTTask_Guard::UWHBTTask_Guard()
{
    NodeName = TEXT("Monster Guard");

    // 몬스터마다 실행 상태 분리
    bCreateNodeInstance = true;
    bNotifyTick = true;
    bNotifyTaskFinished = true;
}

EBTNodeResult::Type UWHBTTask_Guard::ExecuteTask(
    UBehaviorTreeComponent& OwnerComp,
    uint8* NodeMemory)
{
    CleanupGuard();

    AWHMonsterAIController* AI =
        Cast<AWHMonsterAIController>(OwnerComp.GetAIOwner());

    AWHMonsterCharacterBase* Monster = AI
        ? Cast<AWHMonsterCharacterBase>(AI->GetPawn())
        : nullptr;

    AActor* Target = AI ? AI->GetCombatTarget() : nullptr;

    if (!IsValid(Monster) || !Monster->HasAuthority()
        || Monster->IsDead() || !IsValid(Target))
    {
        return EBTNodeResult::Failed;
    }

    // 다른 곳에서 시작한 방어는 가져오지 않음
    if (Monster->IsBlocking())
    {
        return EBTNodeResult::Failed;
    }

    if (!FMath::IsFinite(GuardBreakDistance)
        || !FMath::IsFinite(GuardDuration))
    {
        return EBTNodeResult::Failed;
    }

    const float BreakDistance =
        FMath::Max(0.f, GuardBreakDistance);

    if (FVector::DistSquared2D(
            Monster->GetActorLocation(),
            Target->GetActorLocation())
        > FMath::Square(BreakDistance))
    {
        return EBTNodeResult::Failed;
    }

    // 이동 중단과 방어 상태 설정
    if (!Monster->StartBlocking())
    {
        return EBTNodeResult::Failed;
    }

    GuardMonster = Monster;
    GuardTarget = Target;
    
    // 방어 시작 시 유지 시간을 한 번 결정
    const float Deviation = FMath::IsFinite(GuardTimeDeviation)
        ? FMath::Max(0.f, GuardTimeDeviation)
        : 0.f;

    const float MinDuration =
        FMath::Max(0.1f, GuardDuration - Deviation);

    const float MaxDuration =
        FMath::Max(MinDuration, GuardDuration + Deviation);

    GuardHoldDuration = FMath::FRandRange(
        MinDuration, MaxDuration);

    return EBTNodeResult::InProgress;
}

void UWHBTTask_Guard::TickTask(
    UBehaviorTreeComponent& OwnerComp,
    uint8* NodeMemory,
    float DeltaSeconds)
{
    AWHMonsterCharacterBase* Monster = GuardMonster.Get();
    AActor* Target = GuardTarget.Get();

    AWHMonsterAIController* AI =
        Cast<AWHMonsterAIController>(OwnerComp.GetAIOwner());

    // 사망·방어 취소·대상 변경 시 종료
    if (!IsValid(Monster) || !Monster->HasAuthority()
        || Monster->IsDead() || !Monster->IsBlocking()
        || !IsValid(Target) || !AI
        || AI->GetPawn() != Monster
        || AI->GetCombatTarget() != Target)
    {
        CleanupGuard();
        FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
        return;
    }

    const float BreakDistance =
        FMath::Max(0.f, GuardBreakDistance);

    // 대상이 멀어지면 재접근할 수 있도록 실패로 종료
    if (FVector::DistSquared2D(
            Monster->GetActorLocation(),
            Target->GetActorLocation())
        > FMath::Square(BreakDistance))
    {
        CleanupGuard();
        FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
        return;
    }

    // 처음 뽑은 유지시간은 그대로 두고 마지막 방어 성공 시점부터 계산
    // 계속 맞으면 방어 유지, 공격이 끊기면 이 시간이 지난 뒤 해제
    if (Monster->GetRemainingGuardTime(GuardHoldDuration) <= 0.f)
    {
        // 정상 종료 후 다음 공격 작업으로 진행
        CleanupGuard();
        FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
    }
}

EBTNodeResult::Type UWHBTTask_Guard::AbortTask(
    UBehaviorTreeComponent& OwnerComp,
    uint8* NodeMemory)
{
    CleanupGuard();
    return EBTNodeResult::Aborted;
}

void UWHBTTask_Guard::OnTaskFinished(
    UBehaviorTreeComponent& OwnerComp,
    uint8* NodeMemory,
    EBTNodeResult::Type TaskResult)
{
    CleanupGuard();

    // 성공·실패·중단 모두 이번 방어 요청 종료
    if (UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent())
    {
        BB->SetValueAsBool(TEXT("ShouldGuard"), false);
    }

    Super::OnTaskFinished(OwnerComp, NodeMemory, TaskResult);
}

void UWHBTTask_Guard::CleanupGuard()
{
    AWHMonsterCharacterBase* Monster = GuardMonster.Get();

    // 반복 호출되어도 안전하게 정리
    GuardMonster.Reset();
    GuardTarget.Reset();
    GuardHoldDuration = 0.f;

    if (IsValid(Monster))
    {
        Monster->StopBlocking();
    }
}