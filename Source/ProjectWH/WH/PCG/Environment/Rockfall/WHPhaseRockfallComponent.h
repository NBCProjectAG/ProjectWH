#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WH/PCG/Phases/WHRoomPhaseComponent.h"
#include "WHPhaseRockfallComponent.generated.h"

class AWHFallingRock;
class AWHRandomFloorTrapController;
class UWHRockfallComponent;
class UWHRoomComponent;

// 같은 방을 유지하면서 2페이즈 낙석과 3페이즈 바닥 함정을 제어한다.
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHPhaseRockfallComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHPhaseRockfallComponent();

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Rockfall|Phase")
	bool StartGimmick();

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Rockfall|Phase")
	void StopGimmick();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 기존 방은 자동 배정을 유지한다. 설정 목록으로 제어할 때는 끈다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall|Phase")
	bool bAutoStartWithPhase = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall|Phase")
	TSubclassOf<AWHFallingRock> PillarClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall|Phase", meta = (ClampMin = "1", ClampMax = "10"))
	int32 PillarCount = 5;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall|Phase")
	FName SlotComponentTag = TEXT("RockPillarSlot");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall|Phase", meta = (ClampMin = "0.1"))
	float AttackInterval = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall|Phase")
	int32 Seed = -1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall|Phase")
	bool bStartFloorTrapsInPhase3 = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall|Phase")
	FName FloorControllerComponentTag = TEXT("PhaseFloorTrap");

private:
	UFUNCTION()
	void HandlePhaseChanged(EWHRoomPhaseType PreviousPhase, EWHRoomPhaseType NewPhase);
	void HandleRoomStateChanged(UWHRoomComponent* Room);
	void ApplyPhase(EWHRoomPhaseType Phase);
	void SpawnPillars();
	void SpawnAttackWave();
	void StartFloorTraps();

	TWeakObjectPtr<UWHRoomPhaseComponent> PhaseComponent;
	TWeakObjectPtr<UWHRoomComponent> RoomComponent;
	TWeakObjectPtr<UWHRockfallComponent> AttackSpawner;
	TArray<TWeakObjectPtr<AWHFallingRock>> Pillars;
	TArray<TWeakObjectPtr<AWHRandomFloorTrapController>> StartedFloorControllers;
	FRandomStream RandomStream;
	FTimerHandle AttackTimerHandle;
	int32 AttackWaveNumber = 0;
	bool bRunning = false;
	bool bEndingPlay = false;
};
