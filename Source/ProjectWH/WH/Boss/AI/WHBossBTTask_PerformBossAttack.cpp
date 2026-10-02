#include "WHBossBTTask_PerformBossAttack.h"

#include "WH/Boss/Ability/WHGA_BossCharge.h"
#include "WH/Boss/WHBossMonsterBase.h"

#include "AbilitySystemComponent.h"
#include "AIController.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "GameplayAbilitySpec.h"
#include "WH/Boss/WHBossBaseController.h"

UWHBossBTTask_PerformBossAttack::UWHBossBTTask_PerformBossAttack()
{
    NodeName = TEXT("Perform Boss Charge");
    
    // 각 보스의 태스크 실행 상태를 분리
    bCreateNodeInstance = true;
    
    bNotifyTick = true;
}

EBTNodeResult::Type UWHBossBTTask_PerformBossAttack::ExecuteTask(
    UBehaviorTreeComponent& OwnerComp,
    uint8* NodeMemory)
{
    AAIController* Controller = OwnerComp.GetAIOwner();
    AWHBossMonsterBase* Boss = Controller
        ? Cast<AWHBossMonsterBase>(Controller->GetPawn())
        : nullptr;

    if (IsValid(Boss) == false
        || Boss->HasAuthority() == false)
    {
        return EBTNodeResult::Failed;
    }

    UAbilitySystemComponent* ASC = Boss->GetAbilitySystemComponent();
    if (IsValid(ASC) == false)
    {
        return EBTNodeResult::Failed;
    }

    FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromClass(UWHGA_BossCharge::StaticClass());

    if (Spec == nullptr
        || ASC->TryActivateAbility(Spec->Handle) == false)
    {
        return EBTNodeResult::Failed;
    }

    ActiveASC = ASC;
    ActiveAbilityHandle = Spec->Handle;
    return EBTNodeResult::InProgress;
}

void UWHBossBTTask_PerformBossAttack::TickTask(
    UBehaviorTreeComponent& OwnerComp,
    uint8* NodeMemory,
    float DeltaSeconds)
{
    UAbilitySystemComponent* ASC = ActiveASC.Get();
    if (IsValid(ASC) == false)
    {
        FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
        return;
    }

    const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(ActiveAbilityHandle);

    if (Spec == nullptr || Spec->IsActive() == false)
    {
        if (AWHBossBaseController* Controller = Cast<AWHBossBaseController>(OwnerComp.GetAIOwner()))
        {
            Controller->ChangeTargetAfterAttack();
            UE_LOG(LogTemp, Log, TEXT("타깃 새로 지정"));
        }
        
        ActiveASC.Reset();
        ActiveAbilityHandle = FGameplayAbilitySpecHandle();
        FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
    }
}

EBTNodeResult::Type UWHBossBTTask_PerformBossAttack::AbortTask(
    UBehaviorTreeComponent& OwnerComp,
    uint8* NodeMemory)
{
    if (UAbilitySystemComponent* ASC = ActiveASC.Get())
    {
        ASC->CancelAbilityHandle(ActiveAbilityHandle);
    }

    ActiveASC.Reset();
    ActiveAbilityHandle = FGameplayAbilitySpecHandle();
    return EBTNodeResult::Aborted;
}