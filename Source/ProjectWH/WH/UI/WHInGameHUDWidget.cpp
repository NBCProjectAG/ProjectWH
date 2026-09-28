// Fill out your copyright notice in the Description page of Project Settings.


#include "WHInGameHUDWidget.h"
#include "Components/ProgressBar.h"
#include "Components/Image.h"


void UWHInGameHUDWidget::NativeConstruct()
{
    Super::NativeConstruct();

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
}

void UWHInGameHUDWidget::UpdateHealth(float Current, float Max)
{
    if (HealthPointBar)
    {
        float Percent = (Max > 0.f) ? (Current / Max) : 0.f;
        HealthPointBar->SetPercent(Percent);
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
        TargetMID->SetScalarParameterValue(FName("CooldownPercent"), Percent);
    }
}

