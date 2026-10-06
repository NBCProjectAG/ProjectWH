#include "WHSkillBarViewModel.h"
#include "WHSkillSlotViewModel.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "WH/UI/Core/WHUISettings.h"

namespace
{
	FGameplayTag GetElementSelectedTag()
	{
		return FGameplayTag::RequestGameplayTag(TEXT("State.Element.Selected"), false);
	}
}

UWHSkillBarViewModel::UWHSkillBarViewModel()
{
	Skill1 = CreateDefaultSubobject<UWHSkillSlotViewModel>(TEXT("Skill1"));
	Skill2 = CreateDefaultSubobject<UWHSkillSlotViewModel>(TEXT("Skill2"));
}

void UWHSkillBarViewModel::Bind(APlayerController* InController)
{
	Super::Bind(InController);
	if (InController)
	{
		InController->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::HandlePossessedPawnChanged);
		SetPawn(InController->GetPawn());
	}
	RefreshKeyTexts();
}

void UWHSkillBarViewModel::Unbind()
{
	if (APlayerController* PC = GetController())
	{
		PC->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
		PC->GetWorldTimerManager().ClearTimer(RemainingTimer);
	}
	UnbindAbilitySystem();
	Super::Unbind();
}

void UWHSkillBarViewModel::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	SetPawn(NewPawn);
}

void UWHSkillBarViewModel::SetPawn(APawn* InPawn)
{
	UnbindAbilitySystem();

	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(InPawn);
	AbilitySystem = ASC;
	if (ASC)
	{
		for (int32 SlotIndex = 0; SlotIndex < SlotCount; ++SlotIndex)
		{
			const FGameplayTag CooldownTag = GetCooldownTag(SlotIndex);
			if (CooldownTag.IsValid())
			{
				// 예측 GE와 서버 GE가 겹쳤다 바뀌는 경우도 다시 읽도록 개수 변화마다 받는다
				CooldownTagHandles[SlotIndex] = ASC->RegisterGameplayTagEvent(CooldownTag, EGameplayTagEventType::AnyCountChange)
					.AddUObject(this, &ThisClass::HandleCooldownTagChanged);
			}
		}

		const FGameplayTag ElementTag = GetElementSelectedTag();
		if (ElementTag.IsValid())
		{
			ElementTagHandle = ASC->RegisterGameplayTagEvent(ElementTag, EGameplayTagEventType::NewOrRemoved)
				.AddUObject(this, &ThisClass::HandleElementTagChanged);
		}
	}

	for (int32 SlotIndex = 0; SlotIndex < SlotCount; ++SlotIndex)
	{
		RefreshCooldown(SlotIndex);
	}
	RefreshLocked();
}

void UWHSkillBarViewModel::UnbindAbilitySystem()
{
	if (UAbilitySystemComponent* ASC = AbilitySystem.Get())
	{
		for (int32 SlotIndex = 0; SlotIndex < SlotCount; ++SlotIndex)
		{
			const FGameplayTag CooldownTag = GetCooldownTag(SlotIndex);
			if (CooldownTag.IsValid())
			{
				ASC->RegisterGameplayTagEvent(CooldownTag, EGameplayTagEventType::AnyCountChange).Remove(CooldownTagHandles[SlotIndex]);
			}
		}

		const FGameplayTag ElementTag = GetElementSelectedTag();
		if (ElementTag.IsValid())
		{
			ASC->RegisterGameplayTagEvent(ElementTag, EGameplayTagEventType::NewOrRemoved).Remove(ElementTagHandle);
		}
	}
	for (FDelegateHandle& Handle : CooldownTagHandles)
	{
		Handle.Reset();
	}
	ElementTagHandle.Reset();
	AbilitySystem.Reset();
}

void UWHSkillBarViewModel::HandleCooldownTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	for (int32 SlotIndex = 0; SlotIndex < SlotCount; ++SlotIndex)
	{
		if (Tag == GetCooldownTag(SlotIndex))
		{
			RefreshCooldown(SlotIndex);
		}
	}
}

void UWHSkillBarViewModel::HandleElementTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	RefreshLocked();
}

void UWHSkillBarViewModel::RefreshCooldown(int32 SlotIndex)
{
	UWHSkillSlotViewModel* Slot = GetSlot(SlotIndex);
	const APlayerController* PC = GetController();
	const UWorld* World = PC ? PC->GetWorld() : nullptr;
	if (!Slot || !World)
	{
		return;
	}

	// 예측 GE와 서버 GE가 잠깐 겹칠 수 있다: 가장 오래 남은 쪽 기준
	float Remaining = 0.f;
	float Duration = 0.f;
	const UAbilitySystemComponent* ASC = AbilitySystem.Get();
	const FGameplayTag CooldownTag = GetCooldownTag(SlotIndex);
	if (ASC && CooldownTag.IsValid())
	{
		const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(FGameplayTagContainer(CooldownTag));
		for (const TPair<float, float>& Time : ASC->GetActiveEffectsTimeRemainingAndDuration(Query))
		{
			if (Time.Key > Remaining && Time.Value > 0.f)
			{
				Remaining = Time.Key;
				Duration = Time.Value;
			}
		}
	}

	if (Remaining <= 0.f)
	{
		CooldownEndTimes[SlotIndex] = 0.0;
		Slot->ClearCooldown();
		return;
	}

	const double NewEndTime = World->GetTimeSeconds() + Remaining;
	// 같은 쿨타임에 대해 개수만 바뀐 경우(예측 → 서버 확정)는 애니메이션을 다시 시작하지 않는다
	if (FMath::Abs(NewEndTime - CooldownEndTimes[SlotIndex]) > 0.2)
	{
		CooldownEndTimes[SlotIndex] = NewEndTime;
		Slot->StartCooldown(Remaining, Duration);
	}

	if (!PC->GetWorldTimerManager().IsTimerActive(RemainingTimer))
	{
		PC->GetWorldTimerManager().SetTimer(RemainingTimer, this, &ThisClass::UpdateRemainingSeconds, 0.1f, true);
	}
}

void UWHSkillBarViewModel::UpdateRemainingSeconds()
{
	APlayerController* PC = GetController();
	const UWorld* World = PC ? PC->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}

	bool bAnyActive = false;
	const double Now = World->GetTimeSeconds();
	for (int32 SlotIndex = 0; SlotIndex < SlotCount; ++SlotIndex)
	{
		if (CooldownEndTimes[SlotIndex] <= 0.0)
		{
			continue;
		}
		const double Remaining = CooldownEndTimes[SlotIndex] - Now;
		if (Remaining > 0.0)
		{
			GetSlot(SlotIndex)->SetRemainingSeconds(FMath::CeilToInt(Remaining));
			bAnyActive = true;
		}
		else
		{
			// GE 제거 태그 이벤트가 오기 전이라도 숫자는 0에서 멈춘다
			GetSlot(SlotIndex)->SetRemainingSeconds(0);
		}
	}

	if (!bAnyActive)
	{
		PC->GetWorldTimerManager().ClearTimer(RemainingTimer);
	}
}

void UWHSkillBarViewModel::RefreshLocked()
{
	const UAbilitySystemComponent* ASC = AbilitySystem.Get();
	const FGameplayTag ElementTag = GetElementSelectedTag();
	const bool bLocked = !ASC || (ElementTag.IsValid() && !ASC->HasMatchingGameplayTag(ElementTag));
	Skill1->SetLocked(bLocked);
	Skill2->SetLocked(bLocked);
}

void UWHSkillBarViewModel::RefreshKeyTexts()
{
	const APlayerController* PC = GetController();
	const UEnhancedInputLocalPlayerSubsystem* InputSubsystem = PC
		? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()) : nullptr;
	const UWHUISettings* Settings = GetDefault<UWHUISettings>();
	const TSoftObjectPtr<UInputAction> Actions[SlotCount] = { Settings->Skill1InputAction, Settings->Skill2InputAction };

	for (int32 SlotIndex = 0; SlotIndex < SlotCount; ++SlotIndex)
	{
		FText KeyText;
		const UInputAction* Action = Actions[SlotIndex].LoadSynchronous();
		if (InputSubsystem && Action)
		{
			const TArray<FKey> Keys = InputSubsystem->QueryKeysMappedToAction(Action);
			if (Keys.Num() > 0)
			{
				KeyText = Keys[0].GetDisplayName(false);
			}
		}
		GetSlot(SlotIndex)->SetKeyText(KeyText);
	}
}

UWHSkillSlotViewModel* UWHSkillBarViewModel::GetSlot(int32 SlotIndex) const
{
	return SlotIndex == 0 ? Skill1.Get() : Skill2.Get();
}

FGameplayTag UWHSkillBarViewModel::GetCooldownTag(int32 SlotIndex) const
{
	return FGameplayTag::RequestGameplayTag(SlotIndex == 0 ? TEXT("Cooldown.Skill1") : TEXT("Cooldown.Skill2"), false);
}
