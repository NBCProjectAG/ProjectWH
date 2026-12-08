#pragma once
#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "WHRoomClearChestComponent.generated.h"

class AWHTreasureChest;
class UWHRoomComponent;

/**
 * 기믹방 BP에 배치해 두면, 방이 성공으로 클리어될 때 이 컴포넌트 위치(바닥)에 보물상자를 소환한다.
 * 일반방의 확률 상자(WHRoomProgression)와 달리 항상 나온다. 서버에서만 동작하고 상자는 복제 액터로 클라이언트에 보인다.
 */
UCLASS(ClassGroup=(WH), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHRoomClearChestComponent : public USceneComponent
{
    GENERATED_BODY()
public:
    UWHRoomClearChestComponent();

    /** 비워 두면 기본 보물상자(BP_WHTreasureChest). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Clear Chest")
    TSubclassOf<AWHTreasureChest> ChestClass;

    /** 클리어 후 상자가 나오기까지의 시간(초). 클리어 연출과 겹치지 않게 잠깐 뒤에 소환한다. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="WH|Clear Chest", meta=(ClampMin="0.0", Units="s"))
    float SpawnDelay = 1.5f;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    void HandleRoomStateChanged(UWHRoomComponent* Room);
    void SpawnChest();
    TWeakObjectPtr<UWHRoomComponent> RoomComponent;
    FTimerHandle SpawnTimer;
    bool bSpawned = false;
};
