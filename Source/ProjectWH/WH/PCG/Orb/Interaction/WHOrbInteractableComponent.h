//WHOrbInteractableComponent.h

#pragma once

#include "CoreMinimal.h"
#include "WH/Interaction/WHInteractableComponent.h"
#include "WHOrbInteractableComponent.generated.h"

UCLASS(
	ClassGroup = (WH),
	meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHOrbInteractableComponent
	: public UWHInteractableComponent
{
	GENERATED_BODY()

public:
	UWHOrbInteractableComponent();

	virtual void TickComponent(
		float DeltaTime,
		ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

	virtual void GetLifetimeReplicatedProps(
		TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual bool CanInteract(const APawn* Instigator) const override;

	virtual void Interact(APawn* Instigator) override;

private:
	// 클라이언트는 서버가 계산한 값으로 안내를 표시한다.
	UPROPERTY(Replicated)
	bool bAvailable = false;
};