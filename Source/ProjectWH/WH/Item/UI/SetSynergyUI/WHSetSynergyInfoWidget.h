//WHSetSynergyInfoWidget.h

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TimerManager.h"
#include "WHSetSynergyInfoWidget.generated.h"

class UWHSetSynergyComponent;

UCLASS(Abstract, Blueprintable)
class PROJECTWH_API UWHSetSynergyInfoWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	TWeakObjectPtr<UWHSetSynergyComponent> SynergyComponent;
	FTimerHandle BindRetryTimer;

	void TryBindComponent();

	UFUNCTION()
	void RefreshSynergyText();
};