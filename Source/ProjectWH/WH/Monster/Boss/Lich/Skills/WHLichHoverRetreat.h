#pragma once
#include "WH/Monster/Boss/Lich/AI/WHLichCombatAI.h"
#include "WHLichHoverRetreat.generated.h"

UCLASS(ClassGroup=(Monster),meta=(BlueprintSpawnableComponent,DisplayName="부유 후퇴"))
class PROJECTWH_API UWHLichHoverRetreat : public UWHLichPlannedSkill
{
    GENERATED_BODY()
public:
    UWHLichHoverRetreat();
    UPROPERTY(EditDefaultsOnly,Category="부유 후퇴",meta=(DisplayName="후퇴 거리",ToolTip="한 번 떠오를 때 대상 반대 방향으로 이동할 수평 거리입니다.",Units="cm",ClampMin="1")) float Distance=400.f;
    UPROPERTY(EditDefaultsOnly,Category="부유 후퇴",meta=(DisplayName="부유 높이",ToolTip="후퇴 중 출발·착지 경로에서 위로 떠오르는 최대 높이입니다.",Units="cm",ClampMin="1")) float Height=65.f;
    UPROPERTY(EditDefaultsOnly,Category="부유 후퇴",meta=(DisplayName="후퇴 시간",ToolTip="떠오르기부터 착지까지의 총 시간입니다. 늘리면 같은 거리를 더 천천히 이동합니다.",Units="s",ClampMin=".1")) float Duration=1.f;
    UPROPERTY(EditDefaultsOnly,Category="부유 후퇴",meta=(DisplayName="재사용 대기 시간",ToolTip="이 패턴을 다시 선택하기 전까지의 최소 시간입니다.",Units="s",ClampMin="0")) float Cooldown=14.f;
    bool CanPlanFor_Implementation(APawn* Target) const override;
    bool StartSkill_Implementation(APawn* Target) override;
    bool IsSkillRunning_Implementation() const override { return IsComponentTickEnabled(); }
    void CancelSkill_Implementation() override;
private:
    void TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Fn) override;
    bool FindLanding(APawn* Target,FVector& Goal) const;
    FVector Origin,Destination;
    float Age=0.f;
    double ReadyAt=0.;
};
