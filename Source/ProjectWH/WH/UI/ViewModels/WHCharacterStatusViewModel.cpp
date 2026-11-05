#include "WHCharacterStatusViewModel.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GameFramework/PlayerController.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"

namespace
{
	FGameplayTag GetStatusDeadTag()
	{
		return FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"), false);
	}
}

void UWHCharacterStatusViewModel::Bind(APlayerController* InController)
{
	Super::Bind(InController);
	if (InController)
	{
		InController->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePossessedPawnChanged);
		SetPawn(InController->GetPawn());
	}
}

void UWHCharacterStatusViewModel::Unbind()
{
	if (APlayerController* PC = GetController())
	{
		PC->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
	}
	UnbindAbilitySystem();
	Super::Unbind();
}

void UWHCharacterStatusViewModel::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	SetPawn(NewPawn);
}

void UWHCharacterStatusViewModel::SetPawn(APawn* InPawn)
{
	UnbindAbilitySystem();

	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(InPawn);
	AbilitySystem = ASC;
	if (ASC)
	{
		HealthChangedHandle = ASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetHealthAttribute())
			.AddUObject(this, &ThisClass::HandleAttributeChanged);
		MaxHealthChangedHandle = ASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetMaxHealthAttribute())
			.AddUObject(this, &ThisClass::HandleAttributeChanged);

		const FGameplayTag DeadTag = GetStatusDeadTag();
		if (DeadTag.IsValid())
		{
			DeadTagHandle = ASC->RegisterGameplayTagEvent(DeadTag, EGameplayTagEventType::NewOrRemoved)
				.AddUObject(this, &ThisClass::HandleDeadTagChanged);
		}
	}

	UWHStatusEffectComponent* StatusComponent = InPawn ? InPawn->FindComponentByClass<UWHStatusEffectComponent>() : nullptr;
	StatusEffectSource = StatusComponent;
	if (StatusComponent)
	{
		StatusEffectsHandle = StatusComponent->OnStatusEffectsChanged.AddUObject(this, &ThisClass::HandleStatusEffectsChanged);
	}
	HandleStatusEffectsChanged();
	Refresh();
}

void UWHCharacterStatusViewModel::HandleStatusEffectsChanged()
{
	const UWHStatusEffectComponent* StatusComponent = StatusEffectSource.Get();
	UE_MVVM_SET_PROPERTY_VALUE(StatusEffects, StatusComponent ? StatusComponent->GetStatusEffects() : TArray<FWHStatusEffectStruct>());
}

void UWHCharacterStatusViewModel::UnbindAbilitySystem()
{
	if (UAbilitySystemComponent* ASC = AbilitySystem.Get())
	{
		ASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetHealthAttribute()).Remove(HealthChangedHandle);
		ASC->GetGameplayAttributeValueChangeDelegate(UWHCharacterAttributeSet::GetMaxHealthAttribute()).Remove(MaxHealthChangedHandle);

		const FGameplayTag DeadTag = GetStatusDeadTag();
		if (DeadTag.IsValid())
		{
			ASC->RegisterGameplayTagEvent(DeadTag, EGameplayTagEventType::NewOrRemoved).Remove(DeadTagHandle);
		}
	}
	if (UWHStatusEffectComponent* StatusComponent = StatusEffectSource.Get())
	{
		StatusComponent->OnStatusEffectsChanged.Remove(StatusEffectsHandle);
	}
	HealthChangedHandle.Reset();
	MaxHealthChangedHandle.Reset();
	DeadTagHandle.Reset();
	StatusEffectsHandle.Reset();
	AbilitySystem.Reset();
	StatusEffectSource.Reset();
}

void UWHCharacterStatusViewModel::HandleAttributeChanged(const FOnAttributeChangeData& Data)
{
	Refresh();
}

void UWHCharacterStatusViewModel::HandleDeadTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	Refresh();
}

void UWHCharacterStatusViewModel::Refresh()
{
	const UAbilitySystemComponent* ASC = AbilitySystem.Get();
	const float NewHealth = ASC ? ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute()) : 0.f;
	const float NewMaxHealth = ASC ? ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute()) : 0.f;
	const FGameplayTag DeadTag = GetStatusDeadTag();

	UE_MVVM_SET_PROPERTY_VALUE(Health, NewHealth);
	UE_MVVM_SET_PROPERTY_VALUE(MaxHealth, NewMaxHealth);
	UE_MVVM_SET_PROPERTY_VALUE(HealthPercent, NewMaxHealth > 0.f ? FMath::Clamp(NewHealth / NewMaxHealth, 0.f, 1.f) : 0.f);
	const bool bNewDead = ASC && DeadTag.IsValid() && ASC->HasMatchingGameplayTag(DeadTag);
	UE_MVVM_SET_PROPERTY_VALUE(bIsDead, bNewDead);
	UE_MVVM_SET_PROPERTY_VALUE(DisplayOpacity, bNewDead ? 0.5f : 1.f);

	// 텍스트는 정수 값이 바뀔 때만 새로 만든다
	const int32 HealthInt = FMath::CeilToInt(NewHealth);
	const int32 MaxHealthInt = FMath::CeilToInt(NewMaxHealth);
	if (HealthInt != LastHealthInt || MaxHealthInt != LastMaxHealthInt || HealthText.IsEmpty())
	{
		LastHealthInt = HealthInt;
		LastMaxHealthInt = MaxHealthInt;
		UE_MVVM_SET_PROPERTY_VALUE(HealthText, FText::Format(INVTEXT("{0} / {1}"), FText::AsNumber(HealthInt), FText::AsNumber(MaxHealthInt)));
	}
}
