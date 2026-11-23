#pragma once
#include "CoreMinimal.h"
#include "AIController.h"
#include "BehaviorTree/BTTaskNode.h"
#include "Components/ActorComponent.h"
#include "WHLichCombatAI.generated.h"

class UWHLichOrbCast;
class UWHLichPhaseOneWalk;
class UWHBansheeCursedRainComponent;

// Add one BP subclass as a component on the boss for each additional phase-one spell.
UCLASS(Abstract, Blueprintable, ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHLichPlannedSkill : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHLichPlannedSkill() { bAutoActivate = true; }
    UPROPERTY(EditDefaultsOnly, Category="전투 계획", meta=(ClampMin="1",Units="cm",DisplayName="시전 사거리",ToolTip="이 행동을 선택할 수 있는 최대 대상 거리입니다.")) float Range=900.f;
    UPROPERTY(EditDefaultsOnly, Category="전투 계획", meta=(ClampMin="0.1",DisplayName="행동 비용",ToolTip="전투 계획에서 행동을 비교할 때 사용하는 비용입니다. 다른 조건이 같으면 낮은 값이 유리합니다.")) float Cost=1.f;
    UPROPERTY(EditDefaultsOnly, Category="전투 계획", meta=(DisplayName="붙잡힌 대상 필요",ToolTip="검은 비의 손에 붙잡힌 대상에게만 이 패턴을 계획합니다.")) bool bNeedsGrip=false;
    UFUNCTION(BlueprintNativeEvent, Category="전투 계획") bool CanPlanFor(APawn* Target) const;
    virtual bool CanPlanFor_Implementation(APawn*) const { return true; }
    UFUNCTION(BlueprintNativeEvent, Category="전투 계획") bool StartSkill(APawn* Target);
    virtual bool StartSkill_Implementation(APawn* Target) { return false; }
    UFUNCTION(BlueprintNativeEvent, Category="전투 계획") bool IsSkillRunning() const;
    virtual bool IsSkillRunning_Implementation() const { return false; }
    UFUNCTION(BlueprintNativeEvent, Category="전투 계획") void CancelSkill();
    virtual void CancelSkill_Implementation() {}
};

UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHLichCombatAI : public UActorComponent
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, Category="리치|전투 AI", meta=(ClampMin="1",Units="cm",DisplayName="감지 거리",ToolTip="전투 계획에서 주변 플레이어를 탐색하는 거리입니다. 검은 구 사거리가 더 크면 그 거리를 사용합니다.")) float NoticeRange=1400.f;
    UPROPERTY(EditAnywhere, Category="리치|전투 AI", meta=(ClampMin="1",Units="cm/s",DisplayName="접근 속도",ToolTip="시전 거리 밖의 대상에게 걸어갈 때의 초당 이동 거리입니다.")) float ApproachSpeed=90.f;
    UWHLichCombatAI();
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="리치|전투 구역", meta=(DisplayName="보스 에리어",ToolTip="방에 등록되면 해당 방의 에리어가 자동 지정됩니다. 테스트 맵에서는 리치 인스턴스에 직접 지정할 수 있습니다."))
    TObjectPtr<class AWHChampionArena> CombatArena;
    UFUNCTION(BlueprintPure, Category="리치|전투 구역",meta=(DisplayName="보스 에리어 중앙 바닥 찾기",ToolTip="전투 구역 중앙 아래의 걸을 수 있는 지점을 반환합니다. 에리어나 바닥이 없으면 실패합니다. 서버에서 페이즈 전환 목적지를 구할 때 사용합니다."))
    bool GetArenaGroundCenter(FVector& GroundCenter) const;
    UPROPERTY(EditAnywhere, Category="리치|전투 AI", meta=(ClampMin="1", DisplayName="최대 회전 속도", ToolTip="대상을 향해 몸을 돌리는 최대 속도입니다. 단위는 초당 각도입니다."))
    float FacingTurnRate=180.f;
    bool Plan();
    void Execute();
    void StopCombat();
protected:
    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
private:
    enum class EAction : uint8 { Approach, Rain, Orb, Extra };
    struct FStep { EAction Action; UWHLichPlannedSkill* Skill=nullptr; };
    UPROPERTY(Transient) TObjectPtr<UWHLichOrbCast> Spells;
    UPROPERTY(Transient) TObjectPtr<UWHLichPhaseOneWalk> Walk;
    UPROPERTY(Transient) TObjectPtr<UWHBansheeCursedRainComponent> Rain;
    UPROPERTY(Transient) TArray<TObjectPtr<UWHLichPlannedSkill>> Skills;
    UPROPERTY(Transient) TObjectPtr<UWHLichPlannedSkill> ActiveSkill;
    TWeakObjectPtr<APawn> Target;
    FStep NextStep{EAction::Approach};
    double ExtraRecovery=0.;
    bool bLastWasOrb=false;
    bool HasStepSpace(const FVector& Direction) const;
};

UCLASS()
class PROJECTWH_API AWHLichCombatController : public AAIController
{
    GENERATED_BODY()
protected:
    virtual void OnPossess(APawn* InPawn) override;
    virtual void OnUnPossess() override;
private:
    UPROPERTY(Transient) TObjectPtr<class UBehaviorTree> CombatTree;
};

UCLASS()
class PROJECTWH_API UWHBTTask_LichPlan : public UBTTaskNode
{
    GENERATED_BODY()
public:
    UWHBTTask_LichPlan();
    virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& Tree, uint8* Memory) override;
};
UCLASS()
class PROJECTWH_API UWHBTTask_LichExecute : public UBTTaskNode
{
    GENERATED_BODY()
public:
    UWHBTTask_LichExecute();
    virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& Tree, uint8* Memory) override;
};
