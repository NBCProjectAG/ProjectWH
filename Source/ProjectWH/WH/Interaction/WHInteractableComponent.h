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

	/** 서버 전용. 꾹 누르기 상호작용에서 F를 뗐거나(사망·거리 이탈 포함) 누르기가 끝났을 때 호출한다. F를 누를 때는 Interact가 불린다. */
	virtual void EndHoldInteract(APawn* Instigator) {}

	/** 안내 문구 (예: "루팅") */
	UFUNCTION(BlueprintPure, Category = "WH|Interaction")
	virtual const FText& GetInteractionText() const { return InteractionText; }

	bool IsHoldInteraction() const { return bHoldInteraction; }
	bool IsPromptAtBoundsCenter() const { return bPromptAtBoundsCenter; }
	/** Maximum distance while holding F, measured from the pawn to the target's collision surface. */
	virtual float GetHoldReleaseDistance(float DefaultDistance) const { return DefaultDistance; }

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Interaction")
	FText InteractionText;

	/** true면 F를 누르고 있는 동안 이어지는 상호작용 (예: 수레 밀기). 누르는 동안 이동 외 입력이 막히고, 뗄 때 EndHoldInteract가 불린다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Interaction")
	bool bHoldInteraction = false;

	/** true면 상호작용 안내를 대상 꼭대기 대신 충돌 바운드 중앙(높이 중간)에 띄운다 (예: 키 큰 포탈). HeightOffset은 쓰지 않는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Interaction")
	bool bPromptAtBoundsCenter = false;
};
