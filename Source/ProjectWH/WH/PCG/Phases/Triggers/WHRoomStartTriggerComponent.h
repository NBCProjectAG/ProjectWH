//WHRoomStartTriggerComponent.h

#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "WHRoomStartTriggerComponent.generated.h"

class AWHCharacter;
class UWHRoomComponent;

UENUM(BlueprintType)
enum class EWHRoomStartTriggerConditionType : uint8
{
	EnterArea,
	LeaveArea
};

// 방 BP에 추가하고 위치와 크기로 시작 구역을 지정한다.
UCLASS(
	ClassGroup = (WH),
	meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHRoomStartTriggerComponent
	: public UBoxComponent
{
	GENERATED_BODY()

public:
	UWHRoomStartTriggerComponent();

protected:
	virtual void BeginPlay() override;

	virtual void EndPlay(
		const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Room|Start")
	EWHRoomStartTriggerConditionType TriggerCondition =
		EWHRoomStartTriggerConditionType::EnterArea;

private:
	void CheckStartCondition();

	bool IsEligiblePlayer(
		const AWHCharacter* Player) const;

	bool TryActivateRoom();

	TWeakObjectPtr<UWHRoomComponent> RoomComponent;

	// 이탈 방식은 실제로 구역 안에 있었던 플레이어만 대상으로 한다.
	TSet<TWeakObjectPtr<AWHCharacter>> PlayersSeenInside;

	FTimerHandle CheckTimerHandle;
};