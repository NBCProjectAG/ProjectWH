#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameState.h"
#include "Flow/WHRunPhaseTypes.h"
#include "WHGameState.generated.h"

class UWHRunStateManagerComponent;

UCLASS()
class PROJECTWH_API AWHGameState : public AGameState
{
	GENERATED_BODY()

public:
	AWHGameState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "RunPhase")
	UWHRunStateManagerComponent* GetRunStateManagerComponent() const { return RunStateManagerComponent; }

	/** 지금 층 (1부터). 런 시작 전엔 0. 레벨 담당은 Floor 페이즈 진입 시 이 값과 모드로 층을 구성한다. */
	UFUNCTION(BlueprintPure, Category = "RunPhase|Floor")
	int32 GetCurrentFloor() const { return CurrentFloor; }

	UFUNCTION(BlueprintPure, Category = "RunPhase|Floor")
	EWHFloorModeType GetCurrentFloorMode() const { return CurrentFloorMode; }

	/** 서버: 다음 층으로. 장의 마지막 층이면 결투, 아니면 일반 모드 중 무작위. */
	void AdvanceFloor(int32 FloorsPerChapter);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RunPhase")
	TObjectPtr<UWHRunStateManagerComponent> RunStateManagerComponent;

private:
	UPROPERTY(Replicated)
	int32 CurrentFloor = 0;

	UPROPERTY(Replicated)
	EWHFloorModeType CurrentFloorMode = EWHFloorModeType::None;
};
