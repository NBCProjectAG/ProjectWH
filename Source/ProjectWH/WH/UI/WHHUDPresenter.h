#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TimerManager.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "WHHUDPresenter.generated.h"

class APlayerController;
class APawn;
class UWorld;
class UAbilitySystemComponent;
class UWHInGameHUDWidget;
struct FOnAttributeChangeData;
struct FWHHUDSkillCooldownMessage;

/** Presenter: binds game data/messages and prepares values for one HUD.
 * Real HP remains in ASC/AttributeSet. Local deadlines are presentation state only.
 */
UCLASS()
class PROJECTWH_API UWHHUDPresenter : public UObject
{
    GENERATED_BODY()

public:
    void Initialize(UWHInGameHUDWidget* InView, APlayerController* InController);
    void Shutdown();
    void PresentHealth(float Current, float Max);
    void StartSkillCooldown(int32 SkillIndex, float Duration);

private:
    UFUNCTION()
    void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

    void HandleSkillCooldownRequested(FGameplayTag Channel, const FWHHUDSkillCooldownMessage& Message);
    void HandleHealthChanged(const FOnAttributeChangeData& Data);
    void UnbindHealth();
    void RefreshHealth();
    void RefreshCooldowns();

    TWeakObjectPtr<UWHInGameHUDWidget> View;
    TWeakObjectPtr<APlayerController> BoundController;
    TWeakObjectPtr<UWorld> BoundWorld;
    TWeakObjectPtr<UAbilitySystemComponent> HealthAbilitySystem;
    FDelegateHandle HealthChangedHandle;
    FDelegateHandle MaxHealthChangedHandle;
    FGameplayMessageListenerHandle SkillCooldownListenerHandle;
    FTimerHandle RefreshTimer;

    double SkillCooldownEndTimes[2] = {};
    float SkillCooldownDurations[2] = {};
};