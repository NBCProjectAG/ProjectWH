#pragma once

#include "CoreMinimal.h"
#include "WH/Monster/AI/WHMonsterAIController.h"
#include "WHChampionAIController.generated.h"

// 챔피언 블루프린트의 컨트롤러 클래스로 지정해서 사용하는 보스 전용 컨트롤러
// 보스방 안의 살아 있는 플레이어를 추적. 일반 몬스터의 시야 갱신은 이 컨트롤러에서만 중지
// 제어를 시작할 때 전투 태스크가 들어 있는 행동 트리를 실행 중에 생성
// 챔피언 설정 컴포넌트가 없으면 기본값으로 추가. 개별 설정은 블루프린트에 미리 추가해서 변경
// 공격 능력과 몽타주는 별도로 지정해야 하며 이 컨트롤러가 자동으로 만들어 주지는 않음
UCLASS()
class PROJECTWH_API AWHChampionAIController : public AWHMonsterAIController
{
	GENERATED_BODY()
public:
    // 방 안의 기존 대상을 우선 유지. 퇴장하거나 죽었으면 방 안의 다른 플레이어 선택
    AActor* RefreshArenaTarget();
protected:
    virtual void OnUnPossess() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    TWeakObjectPtr<AActor> ArenaTarget;
    // 대상 유실과 별도로 기록한다. 새 보스를 제어할 때만 초기화한다.
    bool bEntrancePlayed = false;
    FTimerHandle ArenaRefreshTimer;
protected:
	// 전투 설정과 행동 트리를 준비한 뒤 부모의 감지 및 행동 시작 처리 실행
	virtual void OnPossess(APawn* InPawn) override;
};
