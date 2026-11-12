#pragma once

#include "CoreMinimal.h"
#include "WHInteractableComponent.h"
#include "WHCartInteractableComponent.generated.h"

/**
 * 수레의 F키 밀기. F를 누르고 있는 동안 이어지는 상호작용이라 안내 문구는 "밀기", 누르는 동안 이동 외 입력이 막힌다.
 * 실제 밀기 시작/멈춤은 이 클래스를 상속해 Interact / EndHoldInteract에서 처리한다.
 */
UCLASS(ClassGroup = (WH))
class PROJECTWH_API UWHCartInteractableComponent : public UWHInteractableComponent
{
	GENERATED_BODY()

public:
	UWHCartInteractableComponent();
};
