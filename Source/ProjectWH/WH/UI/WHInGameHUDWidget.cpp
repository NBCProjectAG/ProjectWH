#include "WHInGameHUDWidget.h"
#include "WHHUDPresenter.h"
#include "Components/ProgressBar.h"
#include "Components/Image.h"
#include "Materials/MaterialInstanceDynamic.h"

void UWHInGameHUDWidget::NativeConstruct()
{
    Super::NativeConstruct();

    // UImage reuses its dynamic material when this widget is reconstructed.
    SkillCooldownMID_0 = UserSkill1_CoolDownMask ? UserSkill1_CoolDownMask->GetDynamicMaterial() : nullptr;
    SkillCooldownMID_1 = UserSkill2_CoolDownMask ? UserSkill2_CoolDownMask->GetDynamicMaterial() : nullptr;

    if (!Presenter)
    {
        Presenter = NewObject<UWHHUDPresenter>(this);
    }
    Presenter->Initialize(this, GetOwningPlayer());
}

void UWHInGameHUDWidget::NativeDestruct()
{
    if (Presenter)
    {
        Presenter->Shutdown();
    }
    Super::NativeDestruct();
}

void UWHInGameHUDWidget::SetHealthPercent(float Percent)
{
    if (HealthPointBar)
    {
        HealthPointBar->SetPercent(Percent);
    }
}

void UWHInGameHUDWidget::UpdateHealth(float Current, float Max)
{
    if (Presenter)
    {
        Presenter->PresentHealth(Current, Max);
    }
}

void UWHInGameHUDWidget::StartSkillCooldown(int32 SkillIndex, float Duration)
{
    if (Presenter)
    {
        Presenter->StartSkillCooldown(SkillIndex, Duration);
    }
}

void UWHInGameHUDWidget::UpdateSkillCooldown(int32 SkillIndex, float Percent)
{
    UMaterialInstanceDynamic* TargetMID = nullptr;

    if (SkillIndex == 0)
    {
        TargetMID = SkillCooldownMID_0;
    }
    else if (SkillIndex == 1)
    {
        TargetMID = SkillCooldownMID_1;
    }

    if (TargetMID)
    {
        TargetMID->SetScalarParameterValue(FName("CooldownPercent"), FMath::Clamp(Percent, 0.f, 1.f));
    }
}

