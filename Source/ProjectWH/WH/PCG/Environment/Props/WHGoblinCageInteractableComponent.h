#pragma once

#include "CoreMinimal.h"
#include "WH/Interaction/WHInteractableComponent.h"
#include "WHGoblinCageInteractableComponent.generated.h"

/** 고블린 감옥 문 열기/닫기 (F 상호작용). */
UCLASS(ClassGroup = (WH))
class PROJECTWH_API UWHGoblinCageInteractableComponent : public UWHInteractableComponent
{
	GENERATED_BODY()

public:
	UWHGoblinCageInteractableComponent();
	virtual bool CanInteract(const APawn* Instigator) const override;
	virtual void Interact(APawn* Instigator) override;

	/** 현재 문 상태에 맞춰 안내 문구를 바꾼다 (서버/클라 양쪽). */
	void RefreshText(bool bDoorOpen);
};
