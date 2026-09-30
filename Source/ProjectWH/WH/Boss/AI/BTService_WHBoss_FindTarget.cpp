#include "BTService_WHBoss_FindTarget.h"

#include "AIController.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Engine/TriggerBox.h"

#include "WH/Boss/WHBossMonsterBase.h"
#include "WH/Characters/WHCharacter.h"

UBTService_WHBoss_FindTarget::UBTService_WHBoss_FindTarget()
{
	NodeName = TEXT("Find Target");
	Interval = 0.25f;
	RandomDeviation = 0.0f;
	bCallTickOnSearchStart = true;

	// 감시 중인 보스/영역 참조를 서비스 인스턴스별로 관리한다.
	bCreateNodeInstance = true;
	BlackboardKey.AddObjectFilter(this, GET_MEMBER_NAME_CHECKED(UBTService_WHBoss_FindTarget, BlackboardKey), AActor::StaticClass());
	BlackboardKey.SelectedKeyName = TEXT("TargetActor");
}

void UBTService_WHBoss_FindTarget::TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	Super::TickNode(OwnerComp, NodeMemory, DeltaSeconds);

	AAIController* Controller = OwnerComp.GetAIOwner();
	UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();
	if (IsValid(Controller) == true && IsValid(Blackboard) == true)
	{
		UpdateTarget(*Controller, *Blackboard);
	}
}

void UBTService_WHBoss_FindTarget::UpdateTarget(AAIController& Controller, UBlackboardComponent& Blackboard)
{
	if (Controller.HasAuthority() == false)
	{
		return;
	}

	const FName TargetKey = GetSelectedBlackboardKey();
	AWHBossMonsterBase* Boss = Cast<AWHBossMonsterBase>(Controller.GetPawn());
	ATriggerBox* Area = IsValid(Boss) ? Boss->GetTargetArea() : nullptr;

	// 새 보스/영역으로 바뀌면 기존 타깃을 해제한다.
	if (TrackedBoss.Get() != Boss || TrackedArea.Get() != Area)
	{
		TrackedBoss = Boss;
		TrackedArea = Area;
		Blackboard.ClearValue(TargetKey);
	}

	if (IsValid(Boss) == false || Boss->IsDead() == true || IsValid(Area) == false)
	{
		Blackboard.ClearValue(TargetKey);
		return;
	}

	TArray<AWHCharacter*> Candidates;
	Boss->GetTargetCandidates(Candidates);
	if (Candidates.IsEmpty())
	{
		Blackboard.ClearValue(TargetKey);
		return;
	}

	// 공격 완료 등에서 요청했을 때만 재추첨. 현재 타깃도 후보에 포함.
	const bool bRandomSelection = Boss->ConsumeRandomTargetSelectionRequest();
	AWHCharacter* CurrentTarget = Cast<AWHCharacter>(Blackboard.GetValueAsObject(TargetKey));
	if (bRandomSelection == false && Candidates.Contains(CurrentTarget))
	{
		return;
	}

	// 랜덤 재선정 요청이 있으면 랜덤으로, 없으면 후보 배열의 첫 번째 사람을 선택
	const int32 Index = bRandomSelection ? FMath::RandRange(0, Candidates.Num() - 1) : 0;
	Blackboard.SetValueAsObject(TargetKey, Candidates[Index]);
}
