#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "WHPlayerController.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FWHOnMapVisibilityChangedDelegate, bool, bVisible);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWHOnQuickSlotMenuRequestedDelegate);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWHOnQuickSlotItemUsedDelegate);

UCLASS()
class PROJECTWH_API AWHPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AWHPlayerController();

	/** Requests opening/closing the full map UI (Sudden Attack style Tab hold) */
	UFUNCTION(BlueprintCallable, Category = "WH|Input")
	virtual void RequestSetMapVisibility(bool bVisible);

	/** Requests using the registered quickslot item (Q tap) */
	UFUNCTION(BlueprintCallable, Category = "WH|Input")
	virtual void RequestUseQuickSlot();

	/** Requests opening the quickslot item selection dropdown (Q hold >= threshold) */
	UFUNCTION(BlueprintCallable, Category = "WH|Input")
	virtual void RequestOpenQuickSlotMenu();

	UPROPERTY(BlueprintAssignable, Category = "WH|Input")
	FWHOnMapVisibilityChangedDelegate OnMapVisibilityChanged;

	UPROPERTY(BlueprintAssignable, Category = "WH|Input")
	FWHOnQuickSlotMenuRequestedDelegate OnQuickSlotMenuRequested;

	UPROPERTY(BlueprintAssignable, Category = "WH|Input")
	FWHOnQuickSlotItemUsedDelegate OnQuickSlotItemUsed;

protected:
	virtual void BeginPlay() override;
};
