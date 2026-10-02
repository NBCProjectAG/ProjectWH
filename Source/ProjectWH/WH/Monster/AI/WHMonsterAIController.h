


#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "WHMonsterAIController.generated.h"

class UAIPerceptionComponent;
class UAISenseConfig_Sight;
class UAISenseConfig_Hearing;
class UBehaviorTree;

// 접근을 포기한 타깃의 재시도 정보
struct FWHUnreachableTargetMemory
{
	FVector Location = FVector::ZeroVector;
	double RetryTime = 0.0;
};

UCLASS()
class PROJECTWH_API AWHMonsterAIController : public AAIController
{
	GENERATED_BODY()

public:
	AWHMonsterAIController();
	
	// 조사 완료 시 기억한 소음 위치 정리
	void FinishInvestigation();
	
	// 복귀 행동 종료 시 상태 정리
	void FinishReturnHome();
	
	// 피격 시 공격자 정보를 받아 대응
	void NotifyAttackedBy(AActor* Attacker);
	
	// 접근 실패한 타깃을 내려놓고 복귀 요청
	void AbandonUnreachableTarget(AActor* Target);

protected:
	// 몬스터 제어를 시작할 때 호출
	virtual void OnPossess(APawn* InPawn) override;

	// 몬스터 제어를 해제할 때 호출
	virtual void OnUnPossess() override;
	
	// 대상의 감지 상태가 바뀌면 호출
	UFUNCTION()
	void HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);

	// 시야·청각 등의 감지 담당
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monster|AI")
	TObjectPtr<UAIPerceptionComponent> MonsterPerception;

	// 시야 거리·각도 설정
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monster|AI")
	TObjectPtr<UAISenseConfig_Sight> SightConfig;
	
	// 몬스터가 발생시킨 소음 감지 설정
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monster|AI")
	TObjectPtr<UAISenseConfig_Hearing> HearingConfig;

	// 마지막으로 들은 사망 소음 위치
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Monster|AI")
	FVector LastHeardLocation = FVector::ZeroVector;

	// 조사할 소음 위치가 있는지
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Monster|AI")
	bool bHasHeardLocation = false;
	
	// 마지막 위치를 기억한 타깃
	TWeakObjectPtr<AActor> LastKnownTarget;

	// 추적 가능한 동안 확인한 마지막 위치
	FVector LastKnownTargetLocation = FVector::ZeroVector;

	// 저장된 타깃 위치가 있는지
	bool bHasLastKnownTargetLocation = false;
	
	// 이 몬스터가 실행할 행동 트리
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Monster|AI")
	TObjectPtr<UBehaviorTree> MonsterBehaviorTree;
	
	// 현재 보이는 플레이어 중 타깃 선택
	void RefreshVisibleTarget();
		
	// 근접 타깃의 거리와 가림 여부 확인
	bool CanKeepCloseTarget(AActor* TargetActor) const;

	// 근접 유지 중에도 타깃 상태를 주기적으로 확인
	FTimerHandle TargetRefreshTimerHandle;
	
	// 종료 시 타깃 갱신 타이머 정리
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	
	// 플레이어별 접근 실패 기록
	TMap<TWeakObjectPtr<AActor>, FWHUnreachableTargetMemory>
		UnreachableTargets;

	// 아직 재추격을 보류해야 하는지 확인
	bool ShouldSkipUnreachableTarget(AActor* Target);
	
};
