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

	/** 이 클라이언트의 런 서버 맵 로딩이 끝났음 (UWHLoadingSubsystem이 자동 호출) */
	UFUNCTION(Server, Reliable)
	void Server_NotifyLoadingComplete();

	/** 파티 전원 로딩 완료 — 로딩화면을 걷어라 (AWHGameMode가 호출) */
	UFUNCTION(Client, Reliable)
	void Client_NotifyAllPeersReady();

protected:
	virtual void BeginPlay() override;
};
