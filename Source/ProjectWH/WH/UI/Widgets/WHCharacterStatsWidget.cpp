#include "WHCharacterStatsWidget.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"

void UWHCharacterStatsWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePossessedPawnChanged);
		BindToPawn(PC->GetPawn());
	}
}

void UWHCharacterStatsWidget::NativeDestruct()
{
	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	}
	UnbindFromPawn();
	Super::NativeDestruct();
}

void UWHCharacterStatsWidget::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	BindToPawn(NewPawn);
}

void UWHCharacterStatsWidget::BindToPawn(APawn* InPawn)
{
	UnbindFromPawn();
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(InPawn);
	if (ASC)
	{
		BoundASC = ASC;
		AttackPowerChangedHandle = ASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetAttackPowerAttribute())
			.AddUObject(this, &ThisClass::HandleAttributeChanged);
		DefenseChangedHandle = ASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetDefenseAttribute())
			.AddUObject(this, &ThisClass::HandleAttributeChanged);
	}
	RefreshTexts();
}

void UWHCharacterStatsWidget::UnbindFromPawn()
{
	if (UAbilitySystemComponent* ASC = BoundASC.Get())
	{
		ASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetAttackPowerAttribute()).Remove(AttackPowerChangedHandle);
		ASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetDefenseAttribute()).Remove(DefenseChangedHandle);
	}
	BoundASC.Reset();
}

void UWHCharacterStatsWidget::HandleAttributeChanged(const FOnAttributeChangeData& Data)
{
	RefreshTexts();
}

void UWHCharacterStatsWidget::RefreshTexts()
{
	const UAbilitySystemComponent* ASC = BoundASC.Get();
	if (AttackPowerText)
	{
		AttackPowerText->SetText(ASC ? FText::AsNumber(FMath::RoundToInt(ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetAttackPowerAttribute()))) : FText::FromString(TEXT("-")));
	}
	if (DefenseText)
	{
		DefenseText->SetText(ASC ? FText::AsNumber(FMath::RoundToInt(ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetDefenseAttribute()))) : FText::FromString(TEXT("-")));
	}
}
