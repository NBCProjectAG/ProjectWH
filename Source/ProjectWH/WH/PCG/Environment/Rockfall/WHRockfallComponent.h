#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHRockfallComponent.generated.h"

class AWHFallingRock;
class UBoxComponent;
class UWHRoomComponent;

UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHRockfallComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHRockfallComponent();

	// 같은 식별자로 성공한 회차는 다시 실행하지 않는다.
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Rockfall")
	int32 TriggerRockfall(FName BatchId);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Rockfall")
	void StopRockfall();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall")
	bool bStartWithRoom = true;

	// 0이면 자동 반복하지 않는다. 외부 페이즈 신호에서도 직접 호출할 수 있다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall", meta = (ClampMin = "0.0"))
	float RepeatInterval = 0.f;

	// 배열 순서대로 번갈아 사용한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall")
	TArray<TSubclassOf<AWHFallingRock>> RockClasses;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall", meta = (ClampMin = "1", ClampMax = "5"))
	int32 RocksPerBatch = 5;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall", meta = (ClampMin = "1", ClampMax = "10"))
	int32 MaxTotalRocks = 10;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall", meta = (ClampMin = "0.0"))
	float MinimumSpacing = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall", meta = (ClampMin = "1", ClampMax = "100"))
	int32 PlacementAttempts = 40;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Rockfall")
	int32 Seed = -1;

private:
	void HandleRoomStateChanged(UWHRoomComponent* Room);
	void SpawnAutomaticWave();
	bool FindLandingPoint(const AWHFallingRock* Defaults, const TArray<UBoxComponent*>& Areas,
		const TArray<UBoxComponent*>& KeepClearAreas, FVector& OutLocation, FRotator& OutRotation);

	TWeakObjectPtr<UWHRoomComponent> RoomComponent;
	TArray<TWeakObjectPtr<AWHFallingRock>> SpawnedRocks;
	TSet<FName> TriggeredBatches;
	FRandomStream RandomStream;
	FTimerHandle RepeatTimerHandle;
	int32 AutomaticWaveNumber = 0;
	bool bAutomaticStarted = false;
	bool bGeneratingBatch = false;
	bool bEndingPlay = false;
};
