#include "WHInGameHUDWidget.h"
#include "WHHUDPresenter.h"
#include "WHAugmentSelectionWidget.h"
#include "GameFramework/PlayerController.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/ProgressBar.h"
#include "Components/Image.h"
#include "Materials/MaterialInstanceDynamic.h"

UWHInGameHUDWidget::UWHInGameHUDWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    static ConstructorHelpers::FClassFinder<UWHAugmentSelectionWidget> AugmentWidgetBP(
        TEXT("/Game/WH/UI/InGameUI/WBP_WHAugmentSelectionWidget"));
    AugmentSelectionWidgetClass = AugmentWidgetBP.Class;
}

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

    APlayerController* PC = GetOwningPlayer();
    if (PC && PC->IsLocalController() && AugmentSelectionWidgetClass)
    {
        if (!AugmentSelectionWidget)
        {
            AugmentSelectionWidget = CreateWidget<UWHAugmentSelectionWidget>(PC, AugmentSelectionWidgetClass);
        }
        if (AugmentSelectionWidget && !AugmentSelectionWidget->IsInViewport())
        {
            AugmentSelectionWidget->AddToPlayerScreen(20);
        }
    }
}

void UWHInGameHUDWidget::NativeDestruct()
{
    if (Presenter)
    {
        Presenter->Shutdown();
    }
    if (AugmentSelectionWidget)
    {
        AugmentSelectionWidget->RemoveFromParent();
        AugmentSelectionWidget = nullptr;
    }
    for (int32 Index = 0; Index < 2; ++Index)
    {
        bHasGameplayCooldownState[Index] = false;
        GameplayCooldownPercents[Index] = 0.f;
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
    if (SkillIndex < 0 || SkillIndex >= 2) return;
    if (bHasGameplayCooldownState[SkillIndex])
    {
        Percent = GameplayCooldownPercents[SkillIndex];
    }
    Percent = FMath::IsFinite(Percent) ? FMath::Clamp(Percent, 0.f, 1.f) : 0.f;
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



void UWHInGameHUDWidget::SetGameplayCooldownPercent(int32 SkillIndex, float Percent)
{
    if (SkillIndex < 0 || SkillIndex >= 2) return;
    bHasGameplayCooldownState[SkillIndex] = true;
    GameplayCooldownPercents[SkillIndex] = FMath::IsFinite(Percent) ? FMath::Clamp(Percent, 0.f, 1.f) : 0.f;
    UpdateSkillCooldown(SkillIndex, GameplayCooldownPercents[SkillIndex]);
}