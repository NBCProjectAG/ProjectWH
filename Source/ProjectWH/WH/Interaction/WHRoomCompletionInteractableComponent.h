#pragma once

#include "CoreMinimal.h"
#include "WHInteractableComponent.h"
#include "WH/PCG/WHRoomCompletionTypes.h"
#include "WHRoomCompletionInteractableComponent.generated.h"

/** 방 완료 버튼의 F키 상호작용. 사용 가능 여부는 버튼 액터의 복제 상태를 따른다. */
UCLASS(ClassGroup = (WH))
class PROJECTWH_API UWHRoomCompletionInteractableComponent : public UWHInteractableComponent
{
	GENERATED_BODY()

public:
	UWHRoomCompletionInteractableComponent();

	virtual bool CanInteract(const APawn* Instigator) const override;
	virtual void Interact(APawn* Instigator) override;

	void UpdateInteractionText(EWHRoomCompletionResultType Result);
};
