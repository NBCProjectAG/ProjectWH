//WHRoomPhaseComponent.h

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHRoomPhaseComponent.generated.h"

class UWHRoomComponent;

// 방마다 사용할 페이즈 전환 조건을 선택한다.
UENUM(BlueprintType)
enum class EWHRoomPhaseTriggerType : uint8
{
    BossSignal,
    BossHealth UMETA(DisplayName = "Health"),
    ElapsedTime
};

// 같은 방에서 순서대로 진행하는 페이즈 상태다.
UENUM(BlueprintType)
enum class EWHRoomPhaseType : uint8
{
    Waiting,
    Phase1,
    Phase2,
    Phase3,
    Finished
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
    FWHRoomPhaseChanged,
    EWHRoomPhaseType, PreviousPhase,
    EWHRoomPhaseType, NewPhase);

UCLASS(
    ClassGroup = (WH),
    meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHRoomPhaseComponent
    : public UActorComponent
{
    GENERATED_BODY()

public:
    UWHRoomPhaseComponent();

    virtual void GetLifetimeReplicatedProps(
        TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UFUNCTION(BlueprintPure, Category = "WH|Room|Phase")
    EWHRoomPhaseType GetCurrentPhase() const
    {
        return CurrentPhase;
    }

    // 서버에서 Phase1을 시작한다. 중복 시작은 거부한다.
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly,
        Category = "WH|Room|Phase")
    bool StartPhases();

    // 보스 신호 방식에서 바로 다음 페이즈를 요청한다.
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly,
        Category = "WH|Room|Phase")
    bool RequestPhase(EWHRoomPhaseType NewPhase);

    // 몬스터 종류와 무관하게 GAS Health/MaxHealth를 가진 액터를 연결한다.
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly,
        Category = "WH|Room|Phase")
    bool BindHealthTarget(AActor* InTarget);

    UFUNCTION(BlueprintPure, Category = "WH|Room|Phase")
    AActor* GetHealthTarget() const { return HealthTarget.Get(); }

    UFUNCTION(BlueprintPure, Category = "WH|Room|Phase")
    bool UsesHealthTransitions() const
    {
        return TriggerMode == EWHRoomPhaseTriggerType::BossHealth;
    }

    UFUNCTION(BlueprintPure, Category = "WH|Room|Phase")
    bool UsesSignalTransitions() const
    {
        return TriggerMode == EWHRoomPhaseTriggerType::BossSignal;
    }

    // 기존 보스 연결 호출과 BP의 호환성을 유지한다.
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly,
        Category = "WH|Room|Phase")
    bool BindBoss(AActor* InBoss);

    // 페이즈 진행과 자동 검사를 종료한다.
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly,
        Category = "WH|Room|Phase")
    void FinishPhases();

    // 서버는 기믹 실행에 사용한다.
    // 클라이언트는 전달받은 현재 상태의 표현에 사용한다.
    UPROPERTY(BlueprintAssignable, Category = "WH|Room|Phase")
    FWHRoomPhaseChanged OnPhaseChanged;


protected:
    // Existing rooms retain three phases; individual encounters can stop at Phase2.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room|Phase")
    bool bEnablePhase3 = true;
    
    virtual void BeginPlay() override;

    virtual void EndPlay(
        const EEndPlayReason::Type EndPlayReason) override;

    UPROPERTY(EditAnywhere, BlueprintReadOnly,
        Category = "WH|Room|Phase")
    EWHRoomPhaseTriggerType TriggerMode =
        EWHRoomPhaseTriggerType::BossSignal;

    // 방이 진행 상태가 되면 Phase1을 시작한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly,
        Category = "WH|Room|Phase")
    bool bStartWithRoom = true;

    // 체력 비율의 기본값은 방마다 변경할 수 있다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly,
        Category = "WH|Room|Phase|Health",
        meta = (
            ClampMin = "0.01",
            ClampMax = "0.99",
            EditCondition =
                "TriggerMode == EWHRoomPhaseTriggerType::BossHealth"))
    float Phase2HealthRatio = 0.66f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly,
        Category = "WH|Room|Phase|Health",
        meta = (
            ClampMin = "0.01",
            ClampMax = "0.99",
            EditCondition =
                "TriggerMode == EWHRoomPhaseTriggerType::BossHealth"))
    float Phase3HealthRatio = 0.33f;

    // 각 페이즈가 시작된 순간부터 측정하는 지속 시간이다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly,
        Category = "WH|Room|Phase|Time",
        meta = (
            ClampMin = "0.1",
            EditCondition =
                "TriggerMode == EWHRoomPhaseTriggerType::ElapsedTime"))
    float Phase1Duration = 30.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly,
        Category = "WH|Room|Phase|Time",
        meta = (
            ClampMin = "0.1",
            EditCondition =
                "TriggerMode == EWHRoomPhaseTriggerType::ElapsedTime"))
    float Phase2Duration = 30.f;

private:
    void HandleRoomStateChanged(UWHRoomComponent* Room);
    void CheckAutomaticTransition();
    void ChangePhase(EWHRoomPhaseType NewPhase);

    UFUNCTION()
    void OnRep_CurrentPhase(EWHRoomPhaseType PreviousPhase);

    UPROPERTY(ReplicatedUsing = OnRep_CurrentPhase)
    EWHRoomPhaseType CurrentPhase =
        EWHRoomPhaseType::Waiting;

    TWeakObjectPtr<UWHRoomComponent> RoomComponent;
    TWeakObjectPtr<AActor> HealthTarget;

    FTimerHandle TransitionTimerHandle;

    double PhaseStartedAt = 0.0;

    bool bBossBound = false;
    bool bBossBindWarningLogged = false;
    bool bEndingPlay = false;

    // 알림 중 들어온 요청은 현재 알림이 끝난 뒤 적용한다.
    bool bBroadcastingPhase = false;
    bool bHasPendingPhase = false;

    EWHRoomPhaseType PendingPhase =
        EWHRoomPhaseType::Waiting;
};
