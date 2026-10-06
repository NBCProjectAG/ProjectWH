#include "WHSkillBarViewModel.h"
#include "WHSkillSlotViewModel.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Texture2D.h"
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

		if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(InController->GetLocalPlayer()))
		{
			InputSubsystem->ControlMappingsRebuiltDelegate.AddUniqueDynamic(this, &ThisClass::HandleControlMappingsRebuilt);
		}
	}
	RefreshKeyTexts();
	RefreshIcons();
}

void UWHSkillBarViewModel::Unbind()
{
	if (APlayerController* PC = GetController())
	{
		PC->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::HandlePossessedPawnChanged);
		PC->GetWorldTimerManager().ClearTimer(CooldownTimer);
		if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			InputSubsystem->ControlMappingsRebuiltDelegate.RemoveDynamic(this, &ThisClass::HandleControlMappingsRebuilt);
		}
	}
	UnbindAbilitySystem();
	Super::Unbind();
}

void UWHSkillBarViewModel::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	SetPawn(NewPawn);
}

void UWHSkillBarViewModel::HandleControlMappingsRebuilt()
{
	RefreshKeyTexts();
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
		Slot->SetCooldown(0.f, 0.f);
		return;
	}

	CooldownEndTimes[SlotIndex] = World->GetTimeSeconds() + Remaining;
	CooldownDurations[SlotIndex] = Duration;
	Slot->SetCooldown(Remaining, Duration);

	// 원형 마스크가 부드럽게 줄어들도록 쿨타임 동안만 30Hz로 갱신
	if (!PC->GetWorldTimerManager().IsTimerActive(CooldownTimer))
	{
		PC->GetWorldTimerManager().SetTimer(CooldownTimer, this, &ThisClass::UpdateCooldowns, 1.f / 30.f, true);
	}
}

void UWHSkillBarViewModel::UpdateCooldowns()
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
		const float Remaining = static_cast<float>(CooldownEndTimes[SlotIndex] - Now);
		// GE 제거 태그 이벤트가 오기 전이라도 0에서 멈춘다
		GetSlot(SlotIndex)->SetCooldown(Remaining, CooldownDurations[SlotIndex]);
		bAnyActive |= Remaining > 0.f;
	}

	if (!bAnyActive)
	{
		PC->GetWorldTimerManager().ClearTimer(CooldownTimer);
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

void UWHSkillBarViewModel::RefreshIcons()
{
	const UWHUISettings* Settings = GetDefault<UWHUISettings>();
	Skill1->SetIcon(Settings->Skill1Icon.LoadSynchronous());
	Skill2->SetIcon(Settings->Skill2Icon.LoadSynchronous());
}

UWHSkillSlotViewModel* UWHSkillBarViewModel::GetSlot(int32 SlotIndex) const
{
	return SlotIndex == 0 ? Skill1.Get() : Skill2.Get();
}

FGameplayTag UWHSkillBarViewModel::GetCooldownTag(int32 SlotIndex) const
{
	return FGameplayTag::RequestGameplayTag(SlotIndex == 0 ? TEXT("Cooldown.Skill1") : TEXT("Cooldown.Skill2"), false);
}
