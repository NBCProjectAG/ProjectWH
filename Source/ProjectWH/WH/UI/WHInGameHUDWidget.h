#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WHInGameHUDWidget.generated.h"

class UProgressBar;
class UImage;
class UMaterialInstanceDynamic;
class UWHHUDPresenter;

/** View: owns widgets/materials and renders values prepared by the presenter. */
UCLASS()
class PROJECTWH_API UWHInGameHUDWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void SetHealthPercent(float Percent);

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

private:
    // Retained when the same widget is removed/re-added, preserving display deadlines.
    UPROPERTY(Transient)
    TObjectPtr<UWHHUDPresenter> Presenter;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> SkillCooldownMID_0;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> SkillCooldownMID_1;
};