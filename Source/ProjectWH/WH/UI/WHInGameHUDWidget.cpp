// Fill out your copyright notice in the Description page of Project Settings.


#include "WHInGameHUDWidget.h"
#include "Components/ProgressBar.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameplayEffect.h"
#include "GameFramework/PlayerController.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"


void UWHInGameHUDWidget::NativeConstruct()
{
    Super::NativeConstruct();

    BoundController = GetOwningPlayer();
    if (APlayerController* PC = BoundController.Get())
    {
        PC->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePossessedPawnChanged);
        HandlePossessedPawnChanged(nullptr, PC->GetPawn());
    }

    if (UserSkill1_CoolDownMask)
    {
        UMaterialInterface* BaseMat = Cast<UMaterialInterface>(UserSkill1_CoolDownMask->GetBrush().GetResourceObject());
        if (BaseMat)
        {
            SkillCooldownMID_0 = UMaterialInstanceDynamic::Create(BaseMat, this);
            UserSkill1_CoolDownMask->SetBrushFromMaterial(SkillCooldownMID_0);
        }
    }

    if (UserSkill2_CoolDownMask)
    {
        UMaterialInterface* BaseMat = Cast<UMaterialInterface>(UserSkill2_CoolDownMask->GetBrush().GetResourceObject());
        if (BaseMat)
        {
            SkillCooldownMID_1 = UMaterialInstanceDynamic::Create(BaseMat, this);
            UserSkill2_CoolDownMask->SetBrushFromMaterial(SkillCooldownMID_1);
        }
    }

    if (UWorld* World = GetWorld())
    {
        // Keep the deadline when this widget instance is removed and re-added.
        if (CountdownEndTimeSeconds < 0.0)
        {
            CountdownEndTimeSeconds = World->GetTimeSeconds() + 300.0;
        }
        LastDisplayedSeconds = INDEX_NONE;
        RefreshTimedDisplays();
        World->GetTimerManager().SetTimer(CooldownRefreshTimer, this,
            &ThisClass::RefreshTimedDisplays, 0.05f, true);
    }
}

void UWHInGameHUDWidget::RefreshTimedDisplays()
{
    RefreshCooldowns();
    RefreshTimerText();
}

void UWHInGameHUDWidget::RefreshTimerText()
{
    const UWorld* World = GetWorld();
    if (!TimerText || !World || CountdownEndTimeSeconds < 0.0)
    {
        return;
    }

    const int32 RemainingSeconds = FMath::CeilToInt(FMath::Clamp(
        CountdownEndTimeSeconds - World->GetTimeSeconds(), 0.0, 300.0));
    if (RemainingSeconds != LastDisplayedSeconds)
    {
        TimerText->SetText(FText::FromString(FString::Printf(TEXT("%02d:%02d"),
            RemainingSeconds / 60, RemainingSeconds % 60)));
        LastDisplayedSeconds = RemainingSeconds;
    }
}

void UWHInGameHUDWidget::RefreshCooldowns()
{
    const FName CooldownTagNames[] = { FName("Cooldown.Skill1"), FName("Cooldown.Skill2") };
    for (int32 SkillIndex = 0; SkillIndex < 2; ++SkillIndex)
    {
        float Percent = 0.f;
        const FGameplayTag CooldownTag = FGameplayTag::RequestGameplayTag(CooldownTagNames[SkillIndex], false);
        if (UAbilitySystemComponent* ASC = HealthAbilitySystem.Get(); ASC && CooldownTag.IsValid())
        {
            const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(
                FGameplayTagContainer(CooldownTag));
            float LongestRemaining = 0.f;
            for (const TPair<float, float>& Time : ASC->GetActiveEffectsTimeRemainingAndDuration(Query))
            {
                // Use one effect's remaining time and duration together, including cooldown reduction.
                if (Time.Key > LongestRemaining && Time.Value > 0.f)
                {
                    LongestRemaining = Time.Key;
                    Percent = Time.Key / Time.Value;
                }
            }
        }
        UpdateSkillCooldown(SkillIndex, Percent);
    }
}

void UWHInGameHUDWidget::UpdateHealth(float Current, float Max)
{
    if (HealthPointBar)
    {
        float Percent = (Max > 0.f) ? FMath::Clamp(Current / Max, 0.f, 1.f) : 0.f;
        HealthPointBar->SetPercent(Percent);
    }
}

void UWHInGameHUDWidget::NativeDestruct()
{
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(CooldownRefreshTimer);
    }
    if (APlayerController* PC = BoundController.Get())
    {
        PC->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
    }
    BoundController.Reset();
    UnbindHealth();
    Super::NativeDestruct();
}

void UWHInGameHUDWidget::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
    UnbindHealth();
    if (AWHCharacter* Character = Cast<AWHCharacter>(NewPawn))
    {
        HealthAbilitySystem = Character->GetAbilitySystemComponent();
        if (UAbilitySystemComponent* ASC = HealthAbilitySystem.Get())
        {
            HealthChangedHandle = ASC->GetGameplayAttributeValueChangeDelegate(
                UWHCharacterAttributeSet::GetHealthAttribute()).AddUObject(this, &ThisClass::HandleHealthChanged);
            MaxHealthChangedHandle = ASC->GetGameplayAttributeValueChangeDelegate(
                UWHCharacterAttributeSet::GetMaxHealthAttribute()).AddUObject(this, &ThisClass::HandleHealthChanged);
        }
    }
    RefreshHealth();
    RefreshCooldowns();
}

void UWHInGameHUDWidget::UnbindHealth()
{
    if (UAbilitySystemComponent* ASC = HealthAbilitySystem.Get())
    {
        ASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetHealthAttribute()).Remove(HealthChangedHandle);
        ASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetMaxHealthAttribute()).Remove(MaxHealthChangedHandle);
    }
    HealthChangedHandle.Reset();
    MaxHealthChangedHandle.Reset();
    HealthAbilitySystem.Reset();
}

void UWHInGameHUDWidget::RefreshHealth()
{
    if (UAbilitySystemComponent* ASC = HealthAbilitySystem.Get())
    {
        UpdateHealth(ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute()),
            ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute()));
    }
    else
    {
        UpdateHealth(0.f, 0.f);
    }
}

void UWHInGameHUDWidget::HandleHealthChanged(const FOnAttributeChangeData& Data)
{
    RefreshHealth();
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

