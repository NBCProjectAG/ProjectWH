// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHInGameHUDWidget.generated.h"


class UProgressBar;
class UImage;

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

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UProgressBar> HealthPointBar;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> UserSkill1;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> UserSkill2;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> UserSkill1_CoolDownMask;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> UserSkill2_CoolDownMask;

private:
    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> SkillCooldownMID_0;

    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> SkillCooldownMID_1;
};
