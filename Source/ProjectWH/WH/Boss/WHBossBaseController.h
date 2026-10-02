#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "WHBossBaseController.generated.h"

class AWHBossArena;
class AWHCharacter;

UCLASS()
class PROJECTWH_API AWHBossBaseController : public AAIController
{
	GENERATED_BODY()
	
public:
	// 현재 타겟이 생존, 영역안에 있는지 확인
	void RefreshTarget();
	
	// 공격 1회 완료해서 타겟 다시 뽑음
	void ChangeTargetAfterAttack();
	
protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;

private:
	// 실제로 타겟 뽑는 함수
	void SelectTarget(bool bAfterAttack);
};