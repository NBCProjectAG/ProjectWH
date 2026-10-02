#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TimerManager.h"
#include "WHAugmentPresenter.generated.h"

class UWHAugmentSelectionWidget;
class APlayerController;
class APawn;
class UDataTable;
struct FWHAugmentOfferMessageStruct;

/** Presenter: filters local offers, resolves display data and controls offer lifetime. */
UCLASS()
class PROJECTWH_API UWHAugmentPresenter : public UObject
{
    GENERATED_BODY()

public:
    void Initialize(UWHAugmentSelectionWidget* InView, APlayerController* InController, UDataTable* InTable);
    void Shutdown();

private:
    void HandleOffer(FGameplayTag Channel, const FWHAugmentOfferMessageStruct& Message);
    void CheckExpiration();
    void ClearOffer();

    UFUNCTION()
    void HandlePawnChanged(APawn* OldPawn, APawn* NewPawn);

    TWeakObjectPtr<UWHAugmentSelectionWidget> View;
    TWeakObjectPtr<APlayerController> Controller;
    TWeakObjectPtr<UDataTable> DisplayTable;
    TWeakObjectPtr<UWorld> BoundWorld;
    FGameplayMessageListenerHandle OfferListener;
    FTimerHandle ExpirationTimer;
    float EndServerTime = -1.f;
};

