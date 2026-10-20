#pragma once

#include "CoreMinimal.h"
#include "WHBTTask_MeleeAttack.h"
#include "WHBTTask_ArcherCloseCombat.generated.h"

class AWHMonsterCharacterBase;
class UAnimMontage;
class UCurveFloat;

// 후퇴가 선택되지 않거나 뒤가 막히면 기존 근접 공격 사용
UCLASS()
class PROJECTWH_API UWHBTTask_ArcherCloseCombat : public UWHBTTask_MeleeAttack
{
    GENERATED_BODY()
public:
    UWHBTTask_ArcherCloseCombat();

    UPROPERTY(EditAnywhere, Category="Retreat", meta=(ClampMin="0", ClampMax="1"))
    float RetreatChance = 0.7f;
    UPROPERTY(EditAnywhere, Category="Retreat", meta=(ClampMin="0", Units="cm"))
    float TriggerDistance = 180.f;
    UPROPERTY(EditAnywhere, Category="Retreat", meta=(ClampMin="0.1"))
    float RetreatPlayRate = 1.f;
    UPROPERTY(EditAnywhere, Category="Retreat", meta=(ClampMin="0", Units="s"))
    float RetreatCooldown = 3.f;
    UPROPERTY(EditAnywhere, Category="Retreat")
    TObjectPtr<UAnimMontage> RetreatMontage;

protected:
    virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
    virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
    virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;

private:
    bool TryRetreat(UBehaviorTreeComponent& OwnerComp);
    void StopRetreat(UBehaviorTreeComponent& OwnerComp);
    bool bRetreating = false;
    bool bSavedOrientToMovement = false;
    bool bSavedControllerRotation = false;
    bool bSavedPawnControllerYaw = false;
    uint16 RetreatMotionID = 0;
    UPROPERTY(Transient)
    TObjectPtr<UCurveFloat> RetreatTimeCurve;
    double NextRetreatTime = 0.0;
    double RetreatEndTime = 0.0;
    FVector RetreatStart = FVector::ZeroVector;
    FVector RetreatGoal = FVector::ZeroVector;
    TWeakObjectPtr<AWHMonsterCharacterBase> RetreatingMonster;
    TWeakObjectPtr<AActor> RetreatTarget;
};
