#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTTaskNode.h"
#include "GameplayAbilitySpecHandle.h"
#include "WHBTTask_ChampionCombat.generated.h"

class UAbilitySystemComponent;
class AWHMonsterCharacterBase;
class AAIController;
struct FAbilityEndedData;

UENUM()
enum class EWHChampionCombatPhaseType : uint8 { Approach, ApproachSkill, ChargeFollowup, Melee, Watch, KickFollowup, PhaseTwoRoar, JumpSlam, TripleStomp };

// 대상과의 거리를 보고 접근, 근접 공격, 돌진, 발구르기, 간보기를 이어 주는 태스크
// 가까우면 기존 근접 능력의 패턴 선택을 사용하고 멀면 조건에 맞춰 돌진
// 돌진 정상 종료 → 발구르기 → 간보기 순서. 취소된 돌진에는 발구르기를 붙이지 않음
// 방에 살아 있는 플레이어가 없으면 복귀. 대상이 바뀌면 이전 공격과 이동부터 정리
// 공격 모션과 피해 처리는 각 능력에서 담당. 좌우 걷기 애니메이션 연결도 별도 필요
UCLASS()
class PROJECTWH_API UWHBTTask_ChampionCombat : public UBTTaskNode
{
	GENERATED_BODY()
public:
	UWHBTTask_ChampionCombat();
	
protected:
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
	virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual void OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type Result) override;

private:
	EWHChampionCombatPhaseType Phase = EWHChampionCombatPhaseType::Approach;
	TWeakObjectPtr<AActor> Target;
	TWeakObjectPtr<AAIController> ControlledAI;
	TWeakObjectPtr<UAbilitySystemComponent> ActiveASC;
	// 이 태스크가 시작한 능력만 추적해서 중단할 때 다른 능력을 건드리지 않음
	FGameplayAbilitySpecHandle ActiveHandle;
	FDelegateHandle AbilityEndedHandle;
	// 정상 종료와 강제 취소를 구분해 돌진 후속 공격 실행 여부 판단
	bool bActionCancelled = false;
	// 현재 공격의 제한 시각 또는 간보기 종료 시각
	double PhaseEndsAt = 0.;
	// 매 프레임 경로를 새로 요청하지 않도록 다음 이동 요청 시각 보관
	double NextMoveAt = 0.;
	// 마지막 이동 확인 시각과 위치. 접근 중 오래 움직이지 못하면 경로 재요청
	double ProgressAt = 0.;
	FVector ProgressLocation = FVector::ZeroVector;
	float StrafeSign = 1.f;
	// 시작한 능력과 이동, 시선 추적 정리. 중단과 정상 종료에서 공통 사용
	void Cleanup();
	// 종료 알림 연결을 먼저 해제. 취소 요청이 있을 때만 추적 중인 능력 중단
	void ClearActiveAbility(bool bCancel);
	void OnAbilityEnded(const FAbilityEndedData& Data);
	// 이동을 멈춘 뒤 능력 실행. 발동 후 실행 상태가 유지될 때만 성공 반환
	bool StartAbility(AWHMonsterCharacterBase* Monster, FGameplayAbilitySpecHandle Handle);
};
