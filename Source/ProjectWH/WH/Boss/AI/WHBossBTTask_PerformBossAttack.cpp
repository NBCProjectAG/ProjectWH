#include "WHBossBTTask_PerformBossAttack.h"

UWHBossBTTask_PerformBossAttack::UWHBossBTTask_PerformBossAttack()
{
	NodeName = TEXT("Perform Boss Attack");

	// 각 보스의 태스크 실행 상태를 분리
	bCreateNodeInstance = true;

	bNotifyTick = true;
	bNotifyTaskFinished = true;
}