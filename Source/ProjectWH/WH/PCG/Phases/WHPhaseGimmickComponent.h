#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHRoomPhaseComponent.h"
#include "WHPhaseGimmickComponent.generated.h"

class UWHRoomComponent;

USTRUCT(BlueprintType)
struct FWHPhaseGimmickRuleStruct
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    bool bEnabled = true;

    // 방의 Child Actor Component 또는 낙석 관리자에 붙인 Component Tag다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    FName TargetComponentTag = NAME_None;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    EWHRoomPhaseType StartPhase = EWHRoomPhaseType::Phase3;

    // 이 페이즈부터 중지한다. Finished이면 전투가 끝날 때까지 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    EWHRoomPhaseType StopPhase = EWHRoomPhaseType::Finished;
};

// BP 노드 없이 페이즈 구간별로 기존 기믹을 실행한다.
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHPhaseGimmickComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UWHPhaseGimmickComponent();

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room|Phase Gimmicks")
    TArray<FWHPhaseGimmickRuleStruct> GimmickRules;

private:
    UFUNCTION()
    void HandlePhaseChanged(EWHRoomPhaseType PreviousPhase, EWHRoomPhaseType NewPhase);
    void HandleRoomStateChanged(UWHRoomComponent* Room);
    void RefreshGimmicks();
    void StopAll();
    static bool IsSupported(UObject* Target);
    static bool SetRunning(UObject* Target, bool bRunning);

    TWeakObjectPtr<UWHRoomComponent> RoomComponent;
    TWeakObjectPtr<UWHRoomPhaseComponent> PhaseComponent;
    TSet<TWeakObjectPtr<UObject>> ActiveTargets;
    TSet<int32> ReportedRules;
    bool bApplying = false;
    bool bRefreshPending = false;
    bool bEndingPlay = false;
};
