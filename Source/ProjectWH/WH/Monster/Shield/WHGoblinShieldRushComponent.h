#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHGoblinShieldRushComponent.generated.h"

// 방패병 BP에서 돌진 수치를 조절하는 설정. 검병과 기본 고블린에는 붙이지 않는다.
UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHGoblinShieldRushComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    // 끄면 기존 검 공격만 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|ShieldRush") bool bEnableRush = true;
    // 중심 사이 거리(cm). 너무 가까우면 검 공격, 이 구간에 들어오면 돌진을 선택한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|ShieldRush", meta=(ClampMin="0",Units="cm")) float MinDistance = 200.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|ShieldRush", meta=(ClampMin="0",Units="cm")) float MaxDistance = 550.f;
    // 방패를 올려 공격을 알리는 준비 시간. 준비가 끝난 방향으로만 돌진한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|ShieldRush", meta=(ClampMin="0.1",Units="s")) float PrepareTime = .45f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|ShieldRush", meta=(ClampMin="1",Units="cm/s")) float Speed = 500.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|ShieldRush", meta=(ClampMin="0.1",Units="s")) float Duration = 1.f;
    // 같은 대상은 이 간격마다 한 번만 다시 맞는다. 회피 중의 접촉도 한 번으로 소비한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|ShieldRush", meta=(ClampMin="0.1",Units="s")) float HitInterval = .3f;
    // 발동 시점부터 계산. 취소돼도 쿨타임을 돌려 반복 발동을 막는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|ShieldRush", meta=(ClampMin="0",Units="s")) float Cooldown = 6.f;
    // 비어 있으면 검 공격의 피해 표를 사용한다. 전용 타격표를 연결하면 타당 피해를 별도로 조절할 수 있다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|ShieldRush") FName RushDamageId;
    // 현재 가드 돌진 실행 여부. 일반 방어는 공격 중 시작하지 않되, 이 패턴만 방어와 이동을 함께 허용한다.
    bool bRushActive = false;
    double NextRushTime = 0.;
};
