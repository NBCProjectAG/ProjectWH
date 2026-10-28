#pragma once
#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "WHBTTask_ArcherShot.generated.h"
class AWHMonsterCharacterBase;
class UWHArcherArcComponent;
class UBehaviorTree;
class UAnimMontage;

// 원거리 공격 자리에서 직사/곡사를 선택. 직사는 기존 궁수 BP 이벤트를 호출한다.
UCLASS()
class PROJECTWH_API UWHBTTask_ArcherShot : public UBTTaskNode
{
    GENERATED_BODY()
public:
    UWHBTTask_ArcherShot();
    virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp,uint8* NodeMemory) override;
    virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp,uint8* NodeMemory) override;
    virtual void TickTask(UBehaviorTreeComponent& OwnerComp,uint8* NodeMemory,float DeltaSeconds) override;
    // 에디터에서 기존 궁수 원거리 태스크 자리만 교체. 그래프와 실행 노드가 같은 객체를 참조하게 한다.
    UFUNCTION(BlueprintCallable, Category="Monster|Archer|Arc") static bool InstallInTree(UBehaviorTree* Tree);
private:
    TWeakObjectPtr<AWHMonsterCharacterBase> Monster;
    TWeakObjectPtr<UAnimMontage> PlayingMontage;
    bool bUsingArc=false;
    // 곡사 경로가 있으면 쿨타임 중에는 앞으로 접근하지 않고 현재 자리에서 대기.
    bool bWaitingForArc=false;
    // 조준 중 경로 검사는 0.1초마다. 곡사로 바꾼 뒤에는 그 화살을 쏠 때까지 직사로 되돌리지 않는다.
    float PathCheckElapsed=0.f;
    float BlockedElapsed=0.f;
    float Elapsed=0.f;
};
