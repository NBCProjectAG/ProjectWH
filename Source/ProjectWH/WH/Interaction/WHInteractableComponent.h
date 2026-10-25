#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHInteractableComponent.generated.h"

/**
 * UWHInteractableComponent
 * "F로 상호작용할 수 있는 것" 표시. 액터에 이 컴포넌트(의 자식)를 붙이면 UWHInteractionComponent가 대상으로 잡는다.
 * 액터 C++을 고치지 않고 BP에 붙이기만 하면 되게 컴포넌트로 만들었다 (예: 몬스터 BP에 UWHLootComponent).
 */
UCLASS(Abstract, ClassGroup = (WH))
class PROJECTWH_API UWHInteractableComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHInteractableComponent();

	/** 이 플레이어가 지금 상호작용할 수 있는지. 로컬 클라(안내 표시)와 서버(최종 검증) 양쪽에서 불린다. */
	virtual bool CanInteract(const APawn* Instigator) const { return true; }

	/** 서버 전용. UWHInteractionComponent가 거리/CanInteract 검증 후 호출한다. */
	virtual void Interact(APawn* Instigator) {}

	/** 안내 문구 (예: "루팅") */
	UFUNCTION(BlueprintPure, Category = "WH|Interaction")
	virtual const FText& GetInteractionText() const { return InteractionText; }

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Interaction")
	FText InteractionText;
};
