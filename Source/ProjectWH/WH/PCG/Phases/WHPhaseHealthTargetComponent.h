#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHPhaseHealthTargetComponent.generated.h"

class UWHRoomComponent;
class UWHRoomPhaseComponent;

UENUM(BlueprintType)
enum class EWHPhaseHealthTargetSourceType : uint8
{
    SpawnActor,
    TaggedChildActor,
    RegisteredRoomMonster
};

// 방 시작 시 이 방의 체력 기준 대상 하나를 명시적으로 연결한다.
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHPhaseHealthTargetComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UWHPhaseHealthTargetComponent();

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room|Phase Target")
    EWHPhaseHealthTargetSourceType TargetSource = EWHPhaseHealthTargetSourceType::SpawnActor;

    // 생성할 액터 클래스. 등록된 몬스터 방식에서는 대상 필터로 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room|Phase Target")
    TSubclassOf<AActor> TargetClass;

    // SpawnActor 방식에서 정확히 하나의 Scene Component에 붙이는 Component Tag다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room|Phase Target",
        meta = (EditCondition = "TargetSource == EWHPhaseHealthTargetSourceType::SpawnActor"))
    FName SpawnPointComponentTag = TEXT("PhaseHealthTargetSpawn");

    // TaggedChildActor 방식에서 정확히 하나의 Child Actor Component에 붙이는 태그다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room|Phase Target",
        meta = (EditCondition = "TargetSource == EWHPhaseHealthTargetSourceType::TaggedChildActor"))
    FName TargetComponentTag = TEXT("PhaseHealthTarget");

    // 등록된 몬스터를 더 좁힐 때 사용하는 Actor Tag다. 클래스 또는 태그가 필요하다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Room|Phase Target",
        meta = (EditCondition = "TargetSource == EWHPhaseHealthTargetSourceType::RegisteredRoomMonster"))
    FName TargetActorTag = NAME_None;

    // 독립 배치한 방 인스턴스에서 이미 배치된 액터를 직접 고를 때 사용한다.
    UPROPERTY(EditInstanceOnly, Category = "WH|Room|Phase Target")
    TObjectPtr<AActor> TargetActorOverride;

private:
    void HandleRoomStateChanged(UWHRoomComponent* Room);
    void TryBindTarget();
    AActor* ResolveTarget();

    TWeakObjectPtr<UWHRoomComponent> RoomComponent;
    TWeakObjectPtr<UWHRoomPhaseComponent> PhaseComponent;
    TWeakObjectPtr<AActor> SpawnedTarget;
    FTimerHandle BindTimerHandle;
    double BindingStartedAt = 0.0;
    bool bSpawnAttempted = false;
    bool bConfigurationFailed = false;
};
