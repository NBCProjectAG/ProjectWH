#include "WHBossBaseController.h"

#include "WHBossArena.h"
#include "WHBossMonsterBase.h"
#include "WH/Characters/WHCharacter.h"

#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Engine/World.h"

namespace WHBossBlackboard
{
    const FName TargetActor(TEXT("TargetActor"));
}

void AWHBossBaseController::OnPossess(APawn* InPawn)
{
    Super::OnPossess(InPawn);

    if (HasAuthority() == false)
    {
        return;
    }

    AWHBossMonsterBase* Boss = Cast<AWHBossMonsterBase>(InPawn);
    if (IsValid(Boss) == false) // if (IsValid(Boss) == false || Boss->IsDead() == true)
    {
        return;
    }

    UBehaviorTree* BT = Boss->GetBehaviorTree();
    if (IsValid(BT) == false
        || RunBehaviorTree(BT) == false)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("Boss BehaviorTree could not start: %s"),
            *GetNameSafe(Boss));
        return;
    }
    
    AWHBossArena* Arena = Boss->GetCombatArea();

    if (IsValid(Arena) == false)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("Boss CombatArea is not set: %s"),
            *GetNameSafe(Boss));
        return;
    }

    // 플레이어가 영역에 들어오거나 나가면 즉시 갱신
    Arena->OnPlayersChanged.AddUObject(this, &ThisClass::RefreshTarget);
    
    // 보스가 생성되기 전에 이미 들어와 있던 플레이어 처리
    RefreshTarget();
}

void AWHBossBaseController::OnUnPossess()
{
    AWHBossMonsterBase* Boss = Cast<AWHBossMonsterBase>(GetPawn());
    if (IsValid(Boss) == true)
    {
        AWHBossArena* Arena = Boss->GetCombatArea();
        if (IsValid(Arena) == true)
        {
            Arena->OnPlayersChanged.RemoveAll(this);
        }
    }

    Super::OnUnPossess();
}

void AWHBossBaseController::RefreshTarget()
{
    SelectTarget(false);
}

void AWHBossBaseController::ChangeTargetAfterAttack()
{
    SelectTarget(true);
}

void AWHBossBaseController::SelectTarget(bool bAfterAttack)
{
    if (HasAuthority() == false)
    {
        return;
    }
    
    UBlackboardComponent* BB = GetBlackboardComponent();
    if (IsValid(BB) == false)
    {
        return;
    }
    
    AWHBossMonsterBase* Boss = Cast<AWHBossMonsterBase>(GetPawn());
    if (IsValid(Boss) == false)
    {
        return;
    }
    
    AWHBossArena* Arena = Boss->GetCombatArea();
    if (IsValid(Arena) == false)
    {
        return;
    }

    TArray<AWHCharacter*> Players;
    Arena->GetAlivePlayers(Players);

    AWHCharacter* CurrentTarget = Cast<AWHCharacter>(BB->GetValueAsObject(WHBossBlackboard::TargetActor));

    // 현재 타깃이 여전히 영역 안에서 살아 있다면 유지
    if (bAfterAttack == false
        && Players.Contains(CurrentTarget))
    {
        return;
    }

    if (Players.IsEmpty() == true)
    {
        BB->ClearValue(WHBossBlackboard::TargetActor);
        return;
    }
    
    // 공격 후에도 이전 타깃을 제외하지 않음
    const int32 Index = FMath::RandRange(0, Players.Num() - 1);
    BB->SetValueAsObject(WHBossBlackboard::TargetActor, Players[Index]);
}
