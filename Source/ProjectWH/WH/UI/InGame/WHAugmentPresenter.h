#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TimerManager.h"
#include "WH/AbilitySystem/Component/WHAugmentTypes.h"
#include "WHAugmentPresenter.generated.h"

class UWHAugmentSelectionWidget;
class APlayerController;
class APawn;
class UDataTable;

/**
 * Presenter: filters local offers, resolves display data and controls offer lifetime.
 * The same three cards also serve the Stage1 starting element pick (Augment.ElementSelectionPrompted).
 */
UCLASS()
class PROJECTWH_API UWHAugmentPresenter : public UObject
{
    GENERATED_BODY()

public:
    void Initialize(UWHAugmentSelectionWidget* InView, APlayerController* InController, UDataTable* InTable);
    void Shutdown();
    void HandleCardClicked(int32 CardIndex);

private:
    void HandleOffer(FGameplayTag Channel, const FWHAugmentOfferMessageStruct& Message);
    void HandleElementPrompt(FGameplayTag Channel, const FWHAugmentOfferMessageStruct& Message);
    bool IsForLocalPawn(const FWHAugmentOfferMessageStruct& Message) const;
    void CheckExpiration();
    void ClearOffer();

    UFUNCTION()
    void HandlePawnChanged(APawn* OldPawn, APawn* NewPawn);

    TWeakObjectPtr<UWHAugmentSelectionWidget> View;
    TWeakObjectPtr<APlayerController> Controller;
    TWeakObjectPtr<UDataTable> DisplayTable;
    TWeakObjectPtr<UWorld> BoundWorld;
    FGameplayMessageListenerHandle OfferListener;
    FGameplayMessageListenerHandle ElementListener;
    FTimerHandle ExpirationTimer;
    float EndServerTime = -1.f;

    // What each visible card picks. Element mode uses CardElements, otherwise CardNodeIDs.
    TArray<FName> CardNodeIDs;
    TArray<EWHElementType> CardElements;
    bool bElementMode = false;
};

