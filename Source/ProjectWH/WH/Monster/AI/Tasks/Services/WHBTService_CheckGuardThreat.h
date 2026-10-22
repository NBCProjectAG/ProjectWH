


#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTService.h"
#include "WHBTService_CheckGuardThreat.generated.h"

class AWHCharacter;
class AWHMonsterCharacterBase;

UCLASS()
class PROJECTWH_API UWHBTService_CheckGuardThreat : public UBTService
{
    GENERATED_BODY()

public:
    UWHBTService_CheckGuardThreat();

protected:
    // 공격 방향을 검사할 최대 거리
    UPROPERTY(EditAnywhere, Category = "Guard",
        meta = (ClampMin = "0.0", Units = "cm"))
    float ThreatCheckDistance = 600.f;

    // 공격 방향 중심선의 좌우 여유 폭
    UPROPERTY(EditAnywhere, Category = "Guard",
        meta = (ClampMin = "0.0", Units = "cm"))
    float ThreatHalfWidth = 60.f;

    // 몬스터 정면에서 위협을 감지할 반각
    UPROPERTY(EditAnywhere, Category = "Guard",
        meta = (ClampMin = "0.0", ClampMax = "180.0"))
    float GuardViewHalfAngle = 60.f;

    // 한 번의 공격 상태에 대해 방어 시도 확률
    UPROPERTY(EditAnywhere, Category = "Guard",
        meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float GuardChance = 0.6f;

    // 평타가 약 0.2초에 맞으므로 감지 주기까지 포함해 먼저 방어할 여유 확보
    UPROPERTY(EditAnywhere, Category = "Guard",
        meta = (ClampMin = "0.0"))
    float ReactionDelayMin = 0.05f;

    UPROPERTY(EditAnywhere, Category = "Guard",
        meta = (ClampMin = "0.0"))
    float ReactionDelayMax = 0.10f;

    // 연속 방어 요청 제한
    UPROPERTY(EditAnywhere, Category = "Guard",
        meta = (ClampMin = "0.0"))
    float GuardCooldown = 2.f;

    virtual void OnBecomeRelevant(
        UBehaviorTreeComponent& OwnerComp,
        uint8* NodeMemory) override;

    virtual void OnCeaseRelevant(
        UBehaviorTreeComponent& OwnerComp,
        uint8* NodeMemory) override;

    virtual void TickNode(
        UBehaviorTreeComponent& OwnerComp,
        uint8* NodeMemory,
        float DeltaSeconds) override;

private:
    TWeakObjectPtr<AWHCharacter> ObservedTarget;

    // 같은 공격 상태에서 반복 추첨 방지
    bool bAttackHandled = false;

    bool bReactionPending = false;
    double ReactionReadyTime = 0.0;
    double NextGuardAllowedTime = 0.0;

    // 다른 스킬과 구분해 기본 공격 실행 여부 확인
    bool IsBasicAttackActive(const AWHCharacter* Player) const;

    // 공격 방향·거리·시야 검사
    bool IsThreateningMonster(
        const AWHMonsterCharacterBase* Monster,
        const AWHCharacter* Player) const;

    void ResetObservation();
};