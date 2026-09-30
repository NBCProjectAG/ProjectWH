#include "WHHUDPresenter.h"
#include "WHInGameHUDWidget.h"
#include "WHHUDMessages.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"

void UWHHUDPresenter::Initialize(UWHInGameHUDWidget* InView, APlayerController* InController)
{
    Shutdown();
    if (!IsValid(InView) || !IsValid(InController) || !InController->IsLocalController())
    {
        return;
    }

    UWorld* World = InController->GetWorld();
    if (!World)
    {
        return;
    }

    View = InView;
    BoundController = InController;
    BoundWorld = World;
    InController->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePossessedPawnChanged);
    HandlePossessedPawnChanged(nullptr, InController->GetPawn());

    if (UGameplayMessageSubsystem::HasInstance(InController))
    {
        SkillCooldownListenerHandle = UGameplayMessageSubsystem::Get(InController).RegisterListener(
            WHHUDMessageTags::SkillCooldownRequested, this, &ThisClass::HandleSkillCooldownRequested);
    }

    RefreshCooldowns();
    World->GetTimerManager().SetTimer(RefreshTimer, this,
        &ThisClass::RefreshCooldowns, 0.05f, true);
}

void UWHHUDPresenter::Shutdown()
{
    SkillCooldownListenerHandle.Unregister();
    if (UWorld* World = BoundWorld.Get())
    {
        World->GetTimerManager().ClearTimer(RefreshTimer);
    }
    if (APlayerController* PC = BoundController.Get())
    {
        PC->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
    }
    UnbindHealth();
    BoundController.Reset();
    BoundWorld.Reset();
    View.Reset();
}

void UWHHUDPresenter::HandleSkillCooldownRequested(
    FGameplayTag Channel, const FWHHUDSkillCooldownMessage& Message)
{
    APlayerController* PC = BoundController.Get();
    if (PC && PC->IsLocalController() && Message.TargetPlayer.Get() == PC)
    {
        StartSkillCooldown(Message.SkillIndex, Message.Duration);
    }
}

void UWHHUDPresenter::PresentHealth(float Current, float Max)
{
    if (UWHInGameHUDWidget* Widget = View.Get())
    {
        const float Percent = FMath::IsFinite(Current) && FMath::IsFinite(Max) && Max > 0.f
            ? FMath::Clamp(Current / Max, 0.f, 1.f) : 0.f;
        Widget->SetHealthPercent(Percent);
    }
}

void UWHHUDPresenter::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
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

void UWHHUDPresenter::UnbindHealth()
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

void UWHHUDPresenter::RefreshHealth()
{
    if (UAbilitySystemComponent* ASC = HealthAbilitySystem.Get())
    {
        PresentHealth(ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute()),
            ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute()));
    }
    else
    {
        PresentHealth(0.f, 0.f);
    }
}

void UWHHUDPresenter::HandleHealthChanged(const FOnAttributeChangeData& Data)
{
    RefreshHealth();
}


void UWHHUDPresenter::StartSkillCooldown(int32 SkillIndex, float Duration)
{
    UWorld* World = BoundWorld.Get();
    if (!View.IsValid() || !World || SkillIndex < 0 || SkillIndex >= 2
        || !FMath::IsFinite(Duration) || Duration <= 0.f)
    {
        return;
    }

    const double Now = World->GetTimeSeconds();
    if (SkillCooldownEndTimes[SkillIndex] > Now)
    {
        return;
    }

    SkillCooldownDurations[SkillIndex] = Duration;
    SkillCooldownEndTimes[SkillIndex] = Now + Duration;
    View->UpdateSkillCooldown(SkillIndex, 1.f);
}

void UWHHUDPresenter::RefreshCooldowns()
{
    const UWorld* World = BoundWorld.Get();
    if (!View.IsValid() || !World)
    {
        return;
    }

    const double Now = World->GetTimeSeconds();
    for (int32 SkillIndex = 0; SkillIndex < 2; ++SkillIndex)
    {
        float Percent = 0.f;
        if (SkillCooldownDurations[SkillIndex] > 0.f)
        {
            Percent = static_cast<float>(
                (SkillCooldownEndTimes[SkillIndex] - Now)
                / SkillCooldownDurations[SkillIndex]);
        }
        View->UpdateSkillCooldown(SkillIndex, FMath::Clamp(Percent, 0.f, 1.f));
    }
}
