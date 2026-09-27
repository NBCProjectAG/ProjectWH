#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "WHPlayerState.generated.h"

UCLASS()
class PROJECTWH_API AWHPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	AWHPlayerState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 서버: 증강 노드가 적용될 때마다 호출 (UWHAugmentComponent). 직접 고른 것 / 시간 초과 강제 선택 / 시작 속성 구분 없이 적용 순서대로 쌓인다. */
	void AddPickedAugment(FName NodeID);

	/** 이번 런에서 적용된 증강 노드 (DT_WHAugmentNodes RowName). 결과 화면 "이번 런에 탄 테크트리" 표시용. 본인에게만 복제된다. */
	UFUNCTION(BlueprintPure, Category = "WH|Augment")
	const TArray<FName>& GetPickedAugmentHistory() const { return PickedAugmentHistory; }

private:
	UPROPERTY(Replicated)
	TArray<FName> PickedAugmentHistory;
};
