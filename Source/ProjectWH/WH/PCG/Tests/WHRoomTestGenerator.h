//WHRoomTestGenerator.h

#pragma once

#include "CoreMinimal.h"
#include "Generation/DungeonGenerator.h"
#include "TimerManager.h"
#include "WHRoomTestGenerator.generated.h"

class UWHRoomComponent;
class UWHRoomProgression;
class UWHFloorModeData;
class UWHDungeonConfigData;

/** 선택한 방 하나를 생성하고 방 기믹을 시작하는 테스트 전용 생성기. */
UCLASS()
class PROJECTWH_API AWHRoomTestGenerator : public ADungeonGenerator
{
	GENERATED_BODY()

public:
	AWHRoomTestGenerator();

protected:
	virtual void BeginPlay() override;

	virtual void EndPlay(
		const EEndPlayReason::Type EndPlayReason) override;
	
	/** 켜면 Layout.FinalRooms를 포탈로 연결하고 방 이동 기능을 사용한다. */
	UPROPERTY(EditAnywhere, Category = "WH|Room Test")
	bool bEnableRoomConnections = false;

private:
	void GenerateTestRoom();
	void TryStartTestRoom();

	UFUNCTION()
	void HandleTestRoomGenerated(bool bSuccess);

	TWeakObjectPtr<UWHRoomComponent> TestRoom;

	FTimerHandle GenerationStartHandle;
	FTimerHandle PlayerWaitHandle;
	
	UPROPERTY(Transient)
	TObjectPtr<UWHRoomProgression> TestProgression;

	UPROPERTY(Transient)
	TObjectPtr<UWHFloorModeData> TestFloorMode;

	UPROPERTY(Transient)
	TObjectPtr<UWHDungeonConfigData> TestDungeonConfig;
};
