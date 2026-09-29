// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TimerManager.h"
#include "WHInGameHUDWidget.generated.h"


class UProgressBar;
class UImage;
class UTextBlock;
class UAbilitySystemComponent;
struct FOnAttributeChangeData;

/**
 * 
 */


UCLASS()
class PROJECTWH_API UWHInGameHUDWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, Category = "HUD")
    void UpdateHealth(float Current, float Max);

    UFUNCTION(BlueprintCallable, Category = "HUD")
    void UpdateSkillCooldown(int32 SkillIndex, float Percent);

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UProgressBar> HealthPointBar;

    UPROPERTY(meta = (BindWidgetOptional))
    TObjectPtr<UTextBlock> TimerText;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> UserSkill1;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> UserSkill2;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> UserSkill1_CoolDownMask;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> UserSkill2_CoolDownMask;

private:
    UFUNCTION()
    void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

    void UnbindHealth();
    void RefreshHealth();
    void RefreshCooldowns();
    void RefreshTimedDisplays();
    void RefreshTimerText();
    void HandleHealthChanged(const FOnAttributeChangeData& Data);

    FTimerHandle CooldownRefreshTimer;
    double CountdownEndTimeSeconds = -1.0;
    int32 LastDisplayedSeconds = INDEX_NONE;

    TWeakObjectPtr<APlayerController> BoundController;
    TWeakObjectPtr<UAbilitySystemComponent> HealthAbilitySystem;
    FDelegateHandle HealthChangedHandle;
    FDelegateHandle MaxHealthChangedHandle;

    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> SkillCooldownMID_0;

    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> SkillCooldownMID_1;
};
