#include "WHBossSkullKnightController.h"

#include "WHBossMonsterBase.h"
#include "WH/Characters/WHCharacter.h"

#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardComponent.h"

#include "Engine/TriggerBox.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogWHBossSkullKnightAI, Log, All);

void AWHBossSkullKnightController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	if (HasAuthority() == false)
	{
		return;
	}

	const AWHBossMonsterBase* Boss = Cast<AWHBossMonsterBase>(GetPawn()); // 추후에 확장성 고려하면 AWHBossSkullKnight 변경
	if (IsValid(Boss) == false || Boss->IsDead() == true)
	{
		return;
	}

	UBehaviorTree* BehaviorTree = Boss->GetBehaviorTree();
	if (IsValid(BehaviorTree) == false)
	{
		UE_LOG(LogWHBossSkullKnightAI, Warning,
			TEXT("%s has no Behavior Tree assigned."),
			*GetNameSafe(Boss));
		return;
	}
	
	if (RunBehaviorTree(BehaviorTree) == false)
	{
		UE_LOG(LogWHBossSkullKnightAI, Error,
			TEXT("Failed to run Behavior Tree %s for %s."),
			*GetNameSafe(BehaviorTree), *GetNameSafe(Boss));
	}
	
	/*// 블랙보드가 초기화된 뒤 첫 타깃 확인
	RefreshTarget();
	
	// 입장·퇴장·사망·접속 종료 등을 주기적으로 확인
	GetWorldTimerManager().SetTimer(
		TargetRefreshTimer,
		this,
		&AWHBossSkullKnightController::RefreshTarget,
		0.25f,
		true);*/
}

/*void AWHBossSkullKnightController::RefreshTarget()
{
	if (HasAuthority() == false)
	{
		return;
	}

	UBlackboardComponent* BB = GetBlackboardComponent();
	if (IsValid(BB) == false)
	{
		UE_LOG(LogWHBossSkullKnightAI, Error,
			TEXT("[RefreshTarget]블랙보드 없음"));
		return;
	}

	const FName TargetKey(TEXT("TargetActor"));

	AWHBossMonsterBase* Boss = Cast<AWHBossMonsterBase>(GetPawn());
	if (IsValid(Boss) == false || Boss->IsDead() == true)
	{
		BB->ClearValue(TargetKey);
		return;
	}
	
	ATriggerBox* Area = IsValid(Boss) ? Boss->GetTargetArea() : nullptr;
	if (IsValid(Area) == false)
	{
		UE_LOG(LogWHBossSkullKnightAI, Error,
			TEXT("[RefreshTarget]Area 없음"));
		BB->ClearValue(TargetKey);
		return;
	}

	// 현재 영역에 들어와 있는 플레이어 캐릭터 조회
	TArray<AActor*> OverlappingActors;
	Area->GetOverlappingActors(OverlappingActors, AWHCharacter::StaticClass());

	TArray<AWHCharacter*> Candidates;

	for (AActor* Actor : OverlappingActors)
	{
		AWHCharacter* Player = Cast<AWHCharacter>(Actor);

		if (IsValid(Player) == true
			&& Player->IsPlayerControlled() == true
			&& Player->IsDead() == false)
		{
			Candidates.AddUnique(Player);
		}
	}

	// 유효한 플레이어가 없으면 타깃 해제
	if (Candidates.IsEmpty())
	{
		UE_LOG(LogWHBossSkullKnightAI, Warning,
			TEXT("[RefreshTarget]영역에 타겟 없음"));
		BB->ClearValue(TargetKey);
		return;
	}

	// 기존 타깃이 여전히 후보에 있으면 유지
	AWHCharacter* CurrentTarget = Cast<AWHCharacter>(BB->GetValueAsObject(TargetKey));
	if (Candidates.Contains(CurrentTarget))
	{
		return;
	}

	// 최소 1명 이상이므로 안전하게 랜덤 선택
	const int32 Index = FMath::RandRange(0, Candidates.Num() - 1);
	BB->SetValueAsObject(TargetKey, Candidates[Index]);
}

void AWHBossSkullKnightController::OnUnPossess()
{
	GetWorldTimerManager().ClearTimer(TargetRefreshTimer);
	Super::OnUnPossess();
}*/