#include "WHBossSkullKnightController.h"

#include "WHBossSkullKnight.h"
#include "BehaviorTree/BehaviorTree.h"

DEFINE_LOG_CATEGORY_STATIC(LogWHBossSkullKnightAI, Log, All);

void AWHBossSkullKnightController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	if (HasAuthority() == false)
	{
		return;
	}

	const AWHBossSkullKnight* Boss = Cast<AWHBossSkullKnight>(GetPawn()); // 추후에 확장성 고려하면 AWHBossSkullKnight 변경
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
}
