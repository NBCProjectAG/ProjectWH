


#include "WHBTTask_MeleeAttack.h"

#include "AIController.h"
#include "AbilitySystemComponent.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Monster/Ability/WHMonsterMeleeAbility.h"

UWHBTTask_MeleeAttack::UWHBTTask_MeleeAttack()
{
    NodeName = TEXT("Monster Melee Attack");

    // 몬스터마다 실행 상태를 따로 보관
    bCreateNodeInstance = true;
    bNotifyTick = true;
}

EBTNodeResult::Type UWHBTTask_MeleeAttack::ExecuteTask(
    UBehaviorTreeComponent& OwnerComp,
    uint8* NodeMemory)
{
    CachedASC.Reset();
    ActiveAbilityHandle = FGameplayAbilitySpecHandle();

    AAIController* AIController = OwnerComp.GetAIOwner();
    AWHMonsterCharacterBase* Monster = AIController
        ? Cast<AWHMonsterCharacterBase>(AIController->GetPawn())
        : nullptr;

    if (!Monster || !Monster->HasAuthority() || Monster->IsDead())
    {
        return EBTNodeResult::Failed;
    }

    UAbilitySystemComponent* ASC =
        Monster->GetAbilitySystemComponent();

    const TSubclassOf<UWHMonsterMeleeAbility> AbilityClass =
        Monster->GetMeleeAbilityClass();

    if (!ASC || !AbilityClass)
    {
        return EBTNodeResult::Failed;
    }
    
    UBlackboardComponent* Blackboard =
    OwnerComp.GetBlackboardComponent();

    AActor* Target = Blackboard
        ? Cast<AActor>(
            Blackboard->GetValueAsObject(TEXT("TargetActor")))
        : nullptr;

    // 공격 BP에 설정된 값으로 검사
    const UWHMonsterMeleeAbility* AbilityDefaults =
        AbilityClass.GetDefaultObject();

    if (!AbilityDefaults
        || !AbilityDefaults->CanStartMeleeAttack(Monster, Target))
    {
        return EBTNodeResult::Failed;
    }

    FGameplayAbilitySpec* AbilitySpec =
        ASC->FindAbilitySpecFromClass(AbilityClass);

    // 부여받은 능력만 실행
    if (!AbilitySpec || AbilitySpec->IsActive())
    {
        return EBTNodeResult::Failed;
    }

    CachedASC = ASC;
    ActiveAbilityHandle = AbilitySpec->Handle;

    // 접근을 멈추고 공격
    AIController->StopMovement();
    Monster->GetCharacterMovement()->StopMovementImmediately();

    if (!ASC->TryActivateAbility(ActiveAbilityHandle))
    {
        CachedASC.Reset();
        ActiveAbilityHandle = FGameplayAbilitySpecHandle();
        return EBTNodeResult::Failed;
    }

    // 실행 중 목록이 바뀔 수 있으므로 다시 조회
    AbilitySpec = ASC->FindAbilitySpecFromHandle(ActiveAbilityHandle);

    if (!AbilitySpec || !AbilitySpec->IsActive())
    {
        CachedASC.Reset();
        ActiveAbilityHandle = FGameplayAbilitySpecHandle();
        return EBTNodeResult::Failed;
    }

    // 공격이 끝날 때까지 이 작업 유지
    return EBTNodeResult::InProgress;
}

void UWHBTTask_MeleeAttack::TickTask(
    UBehaviorTreeComponent& OwnerComp,
    uint8* NodeMemory,
    float DeltaSeconds)
{
    UAbilitySystemComponent* ASC = CachedASC.Get();

    if (!ASC)
    {
        ActiveAbilityHandle = FGameplayAbilitySpecHandle();
        FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
        return;
    }

    const FGameplayAbilitySpec* AbilitySpec =
        ASC->FindAbilitySpecFromHandle(ActiveAbilityHandle);

    if (AbilitySpec && AbilitySpec->IsActive())
    {
        return;
    }

    // 능력이 종료되면 다음 BT 작업으로 진행
    const EBTNodeResult::Type Result = AbilitySpec
        ? EBTNodeResult::Succeeded
        : EBTNodeResult::Failed;

    CachedASC.Reset();
    ActiveAbilityHandle = FGameplayAbilitySpecHandle();

    FinishLatentTask(OwnerComp, Result);
}

EBTNodeResult::Type UWHBTTask_MeleeAttack::AbortTask(
    UBehaviorTreeComponent& OwnerComp,
    uint8* NodeMemory)
{
    UAbilitySystemComponent* ASC = CachedASC.Get();
    const FGameplayAbilitySpecHandle Handle = ActiveAbilityHandle;

    CachedASC.Reset();
    ActiveAbilityHandle = FGameplayAbilitySpecHandle();

    // 이 작업에서 실행한 공격만 취소
    if (ASC && Handle.IsValid())
    {
        ASC->CancelAbilityHandle(Handle);
    }

    return EBTNodeResult::Aborted;
}
