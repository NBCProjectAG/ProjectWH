#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHTutorialAreaTrigger.generated.h"

class UBoxComponent;

/**
 * AWHTutorialAreaTrigger
 * 튜토리얼 레벨에 놓는 영역. 플레이어 캐릭터가 들어오면 서버에서 ApproachArea 목표를 보고한다.
 */
UCLASS()
class PROJECTWH_API AWHTutorialAreaTrigger : public AActor
{
	GENERATED_BODY()

public:
	AWHTutorialAreaTrigger();

protected:
	virtual void NotifyActorBeginOverlap(AActor* OtherActor) override;

	UPROPERTY(VisibleAnywhere, Category = "Tutorial")
	TObjectPtr<UBoxComponent> Box;
};
