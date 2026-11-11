


#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "WHMonsterAIController.generated.h"

class UAIPerceptionComponent;
class UAISenseConfig_Sight;
class UAISenseConfig_Hearing;
class AWHMonsterCharacterBase;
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

	// 일반 고블린 계열과 별도 상속인 샤먼만 공유한다. 챔피언은 제외한다.
	static bool IsSharedSightMember(const AWHMonsterCharacterBase* Monster);
	
	// 조사 완료 시 기억한 소음 위치 정리
	void FinishInvestigation();
	
	// 복귀 행동 종료 시 상태 정리
	void FinishReturnHome();
	
	// 피격 시 공격자 정보를 받아 대응
	void NotifyAttackedBy(AActor* Attacker);
	
	// 접근 실패한 타깃을 내려놓고 복귀 요청
	void AbandonUnreachableTarget(AActor* Target);
	
	// 현재 직접 추적 중인 플레이어 조회
	AActor* GetCombatTarget() const;

	// 동료 지원을 끝내고 마지막 지원 위치 조사
	void FinishSupport();

    // 방어물 어그로 중 플레이어에게 맞으면 마지막 피격부터 이 시간 동안 반격한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Monster|Defense",meta=(ClampMin="0",Units="s"))
    float DefenseRetaliationDuration=5.f;

protected:
	// 몬스터 제어를 시작할 때 호출
	virtual void OnPossess(APawn* InPawn) override;

	// 컨트롤러를 공유해도 감지 범위는 소유 몬스터 기준으로 적용
	void ApplyMonsterPerceptionSettings(const AWHMonsterCharacterBase* Monster);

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
	
	// 주변 고블린이 직접 보고 있는 플레이어의 위치만 전달받는다.
	// 전달받은 정보는 재전파하지 않고, 직접 발견 전에는 조사 위치로만 사용한다.
	AActor* FindSharedObservedTarget(FVector& OutLocation);
	double NextSharedSightRefreshTime = 0.0;
	TWeakObjectPtr<AActor> SharedObservedTarget;
	TWeakObjectPtr<AWHMonsterCharacterBase> SharedObserver;
	FVector SharedObservedLocation = FVector::ZeroVector;

	// 현재 보이는 플레이어 중 타깃 선택
	void RefreshVisibleTarget();
	
	// 살아 있는 플레이어인지 확인
	bool IsValidCombatTarget(const AActor* TargetActor) const;
		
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
	
	// 주변 동료에게 지원 요청
	void BroadcastSupportRequest();

	// 지원 요청한 동료를 따라갈 수 있는지 확인
	bool TryStartSupport(AWHMonsterCharacterBase* Ally);

	// 지원 대상의 사망·추격 종료 등을 확인
	void UpdateSupport();

	// 이번 교전에서 지원 알림을 처리했는지
	bool bSupportAlertHandled = false;

	// 지원 종료 후 조사할, 동료가 마지막으로 전달한 적 위치
	FVector LastSupportLocation = FVector::ZeroVector;

	// 지원 시작 시간
	// 음수면 지원 중이 아님
	double SupportStartTime = -1.0;
	
	// 지원 요청의 최소 간격 제한
	double NextSupportRequestTime = 0.0;
	
    TWeakObjectPtr<AActor> DefenseRetaliationTarget;
    double DefenseRetaliationEndsAt=-1.;
};
