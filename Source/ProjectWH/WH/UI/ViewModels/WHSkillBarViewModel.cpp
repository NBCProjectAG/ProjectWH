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
#include "Engine/DataTable.h"
#include "WH/AbilitySystem/Component/WHAugmentTypes.h"
#include "WH/Core/WHPlayerState.h"
#include "WH/Record/WHRecordSettings.h"
#include "WH/Item/Types/WHItemRarityStyle.h"
#include "WH/UI/Core/WHUISettings.h"
#include "WHAugmentSelectViewModel.h"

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
	BindPlayerState();
	RefreshKeyTexts();
	RefreshIcons();
}

void UWHSkillBarViewModel::Unbind()
{
	UnbindPlayerState();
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
	BindPlayerState();	// 컨트롤러가 처음 묶일 땐 PlayerState가 아직 없을 수 있다
	RefreshIcons();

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
	// HUD가 PlayerState보다 먼저 묶였을 수 있다 — 원소를 고르는 시점에 다시 시도하고 아이콘을 읽는다
	BindPlayerState();
	RefreshIcons();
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

void UWHSkillBarViewModel::BindPlayerState()
{
	const APlayerController* PC = GetController();
	AWHPlayerState* PlayerState = PC ? PC->GetPlayerState<AWHPlayerState>() : nullptr;
	if (PlayerState == BoundPlayerState.Get())
	{
		return;
	}
	UnbindPlayerState();
	if (PlayerState)
	{
		BoundPlayerState = PlayerState;
		PickedAugmentsHandle = PlayerState->OnPickedAugmentsChanged.AddUObject(this, &ThisClass::RefreshIcons);
	}
}

void UWHSkillBarViewModel::UnbindPlayerState()
{
	if (AWHPlayerState* PlayerState = BoundPlayerState.Get())
	{
		PlayerState->OnPickedAugmentsChanged.Remove(PickedAugmentsHandle);
	}
	PickedAugmentsHandle.Reset();
	BoundPlayerState.Reset();
}

void UWHSkillBarViewModel::RefreshIcons()
{
	const UWHUISettings* Settings = GetDefault<UWHUISettings>();
	TSoftObjectPtr<UTexture2D> Icons[SlotCount] = { Settings->Skill1Icon, Settings->Skill2Icon };
	FLinearColor Rarities[SlotCount] = { WHItemRarityStyle::GetBaseColor(EWHItemRarityType::Common), WHItemRarityStyle::GetBaseColor(EWHItemRarityType::Common) };
	const FGameplayTag SkillTags[SlotCount] = {
		FGameplayTag::RequestGameplayTag(TEXT("Ability.Skill1"), false),
		FGameplayTag::RequestGameplayTag(TEXT("Ability.Skill2"), false) };

	// 적용된 증강 중 그 칸 노드에 아이콘이 있으면 가장 최근 것이 이긴다 (티어가 오르거나 조합으로 바뀌면 따라간다)
	if (const AWHPlayerState* PlayerState = BoundPlayerState.Get())
	{
		for (const FName& NodeId : PlayerState->GetSkillAugmentOrder())
		{
			for (const TSoftObjectPtr<UDataTable>& TablePtr : GetDefault<UWHRecordSettings>()->AugmentTables)
			{
				const UDataTable* Table = TablePtr.LoadSynchronous();
				const FWHAugmentNodeRow* Row = Table ? Table->FindRow<FWHAugmentNodeRow>(NodeId, TEXT("SkillBar"), false) : nullptr;
				if (!Row)
				{
					continue;
				}
				for (int32 SlotIndex = 0; SlotIndex < SlotCount; ++SlotIndex)
				{
					if (!Row->Icon.IsNull() && Row->SkillTag == SkillTags[SlotIndex])
					{
						Icons[SlotIndex] = Row->Icon;
						Rarities[SlotIndex] = UWHAugmentSelectViewModel::GetNodeRarityColor(*Row);
					}
				}
				break;
			}
		}
	}

	Skill1->SetIcon(Icons[0].LoadSynchronous());
	Skill2->SetIcon(Icons[1].LoadSynchronous());
	Skill1->SetRarityColor(Rarities[0]);
	Skill2->SetRarityColor(Rarities[1]);
}

UWHSkillSlotViewModel* UWHSkillBarViewModel::GetSlot(int32 SlotIndex) const
{
	return SlotIndex == 0 ? Skill1.Get() : Skill2.Get();
}

FGameplayTag UWHSkillBarViewModel::GetCooldownTag(int32 SlotIndex) const
{
	return FGameplayTag::RequestGameplayTag(SlotIndex == 0 ? TEXT("Cooldown.Skill1") : TEXT("Cooldown.Skill2"), false);
}
