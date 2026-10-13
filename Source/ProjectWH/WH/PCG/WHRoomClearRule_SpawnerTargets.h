//WHRoomClearRule_SpawnerTargets.h

#pragma once

#include "CoreMinimal.h"
#include "WHRoomClearRule.h"
#include "TimerManager.h"
#include "WHRoomClearRule_SpawnerTargets.generated.h"

/**
 * 지정한 ZoneTag의 스포너가 생성한 몬스터만 처치 대상으로 삼는다.
 * 방 시작 자동 소환 + 단일 웨이브 구성용.
 */
UCLASS(DisplayName = "Kill Spawner Targets")
class PROJECTWH_API UWHRoomClearRule_SpawnerTargets
	: public UWHRoomClearRule
{
	GENERATED_BODY()

public:
	virtual void BeginRule_Implementation() override;
	virtual void EndRule_Implementation() override;

	/** 목표 스포너의 ZoneTag와 같은 값으로 설정한다. */
	UPROPERTY(EditAnywhere, Category = "WH|Room|Targets")
	FName TargetZoneTag = NAME_None;

private:
	void CheckTargets();
	void StopWithError(const TCHAR* Reason);

	TArray<TWeakObjectPtr<AWHMonsterCharacterBase>> PendingTargets;
	FTimerHandle CheckTimerHandle;
};