#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHInGameHUDWidget.generated.h"

class UProgressBar;
class UImage;
class UMaterialInstanceDynamic;
class UWHHUDPresenter;
class UWHAugmentSelectionWidget;

/** View: owns widgets/materials and renders values prepared by the presenter. */
UCLASS()
class PROJECTWH_API UWHInGameHUDWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    UWHInGameHUDWidget(const FObjectInitializer& ObjectInitializer);
    void SetHealthPercent(float Percent);

    // PC-supplied actual GAS state takes precedence over legacy preview timers.
    void SetGameplayCooldownPercent(int32 SkillIndex, float Percent);

    UFUNCTION(BlueprintCallable, Category = "HUD")
    void UpdateSkillCooldown(int32 SkillIndex, float Percent);

    // Compatibility adapters for existing Blueprint calls; no calculation here.
    UFUNCTION(BlueprintCallable, Category = "HUD")
    void UpdateHealth(float Current, float Max);

    UFUNCTION(BlueprintCallable, Category = "HUD")
    void StartSkillCooldown(int32 SkillIndex, float Duration);

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UProgressBar> HealthPointBar;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> UserSkill1_CoolDownMask;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> UserSkill2_CoolDownMask;

    // Kept mounted so GMR offers can be received before the popup is visible.
    UPROPERTY(EditDefaultsOnly, Category = "HUD|Augment")
    TSubclassOf<UWHAugmentSelectionWidget> AugmentSelectionWidgetClass;

private:
    bool bHasGameplayCooldownState[2] = {};
    float GameplayCooldownPercents[2] = {};

    UPROPERTY(Transient)
    TObjectPtr<UWHAugmentSelectionWidget> AugmentSelectionWidget;

    // Retained when the same widget is removed/re-added, preserving display deadlines.
    UPROPERTY(Transient)
    TObjectPtr<UWHHUDPresenter> Presenter;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> SkillCooldownMID_0;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> SkillCooldownMID_1;
};
