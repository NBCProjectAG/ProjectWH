#include "WHBonfireComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/AbilitySystem/Component/WHAugmentComponent.h"
#include "WH/Core/WHGameMode.h"
#include "WH/Core/WHGameState.h"
#include "WH/Core/Flow/WHRunStateManagerComponent.h"
#include "WH/Core/WHPlayerController.h"
#include "WH/Tutorial/WHTutorialGameMode.h"

namespace
{
	/** 현재 런 페이즈 (복제되므로 클라/서버 같은 판정). 매니저가 없으면 nullptr */
	const FWHRunPhaseStateDataStruct* GetRunPhaseData(const UWorld* World)
	{
		const AWHGameState* GS = World ? World->GetGameState<AWHGameState>() : nullptr;
		const UWHRunStateManagerComponent* Manager = GS ? GS->GetRunStateManagerComponent() : nullptr;
		return Manager ? &Manager->GetCurrentPhaseStateData() : nullptr;
	}

	bool IsFloorPhase(const UWorld* World)
	{
		const FWHRunPhaseStateDataStruct* Data = GetRunPhaseData(World);
		return Data && Data->PhaseType == EWHRunPhaseType::Floor;
	}
}

UWHBonfireComponent::UWHBonfireComponent()
{
	InteractionText = NSLOCTEXT("WHBonfire", "Bonfire", "화톳불");
	SetIsReplicatedByDefault(true); // StartAugment: UsedPlayers 복제
}

void UWHBonfireComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UWHBonfireComponent, UsedPlayers);
}

bool UWHBonfireComponent::CanInteract(const APawn* Instigator) const
{
	if (!Instigator)
	{
		return false;
	}

	if (BonfireType == EWHBonfireType::ElementSelect)
	{
		const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Instigator);
		const FGameplayTag SelectedTag = FGameplayTag::RequestGameplayTag(TEXT("State.Element.Selected"), false);
		return ASC && SelectedTag.IsValid() && !ASC->HasMatchingGameplayTag(SelectedTag);
	}

	if (BonfireType == EWHBonfireType::AugmentTest)
	{
		return true;
	}

	// 시작 방 화톳불: 층 진행 중에만, 이 화톳불(= 이번 층)에서 아직 안 쓴 사람만
	if (BonfireType == EWHBonfireType::StartAugment)
	{
		return IsFloorPhase(GetWorld()) && !UsedPlayers.Contains(Instigator->GetPlayerState());
	}

	// 튜토리얼에서는 일반 Rest 화톳불을 강화 선택 단계에만 사용한다.
	if (const AWHTutorialGameMode* Tutorial = GetWorld()->GetAuthGameMode<AWHTutorialGameMode>())
	{
		return Tutorial->IsAugmentSelectionStep();
	}
	if (const AWHPlayerController* PC = Cast<AWHPlayerController>(Instigator->GetController()))
	{
		const FWHTutorialProgressStruct& Progress = PC->GetTutorialProgress();
		if (Progress.IsValid())
		{
			return Progress.Objective == EWHTutorialObjectiveType::AugmentSelected && !Progress.bCompleted;
		}
	}

	// 휴식 화톳불은 화톳불 방 페이즈에서만 (붕괴 중 제외). 페이즈는 복제되므로 클라/서버 같은 판정.
	const FWHRunPhaseStateDataStruct* Data = GetRunPhaseData(GetWorld());
	return Data && Data->PhaseType == EWHRunPhaseType::Bonfire && !Data->Payload.bCollapsing;
}

void UWHBonfireComponent::Interact(APawn* Instigator)
{
	if (BonfireType == EWHBonfireType::ElementSelect)
	{
		const AWHCharacter* Character = Cast<AWHCharacter>(Instigator);
		if (UWHAugmentComponent* AugmentComponent = Character ? Character->GetAugmentComponent() : nullptr)
		{
			AugmentComponent->PromptStartingElementSelection();
		}
		return;
	}

	if (BonfireType == EWHBonfireType::AugmentTest)
	{
		ShowAugmentOffer(Instigator);
		return;
	}

	if (BonfireType == EWHBonfireType::StartAugment)
	{
		UsedPlayers.Add(Instigator->GetPlayerState());
		ShowAugmentOffer(Instigator);
		return;
	}

	if (AWHTutorialGameMode* Tutorial = GetWorld()->GetAuthGameMode<AWHTutorialGameMode>())
	{
		Tutorial->BeginAugmentSelection(Instigator);
		return;
	}

	if (AWHGameMode* GameMode = GetWorld()->GetAuthGameMode<AWHGameMode>())
	{
		GameMode->NotifyBonfireInteracted(Instigator->GetPlayerState());
	}
}

void UWHBonfireComponent::ShowAugmentOffer(APawn* Instigator)
{
	const AWHCharacter* Character = Cast<AWHCharacter>(Instigator);
	UWHAugmentComponent* AugmentComponent = Character ? Character->GetAugmentComponent() : nullptr;
	const AWHGameMode* GameMode = GetWorld()->GetAuthGameMode<AWHGameMode>();
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (!AugmentComponent || !GameMode || !GameState)
	{
		return;
	}

	// 실제 화톳불 페이즈와 같은 순서: 후보 뽑기 → 보여주기 → 마감되면 무작위 적용
	AugmentComponent->ServerRollAugmentChoices(GameMode->GetAugmentChoiceCount());
	const float SelectSeconds = GameMode->GetAugmentSelectSeconds();
	AugmentComponent->ServerShowPendingOffer(GameState->GetServerWorldTimeSeconds() + SelectSeconds);

	// StartAugment: 마감 전에 화톳불 페이즈로 넘어갔으면 그쪽에서 새 후보를 굴리므로 건드리지 않는다
	FTimerHandle TimeoutHandle;
	TWeakObjectPtr<UWHAugmentComponent> WeakAugment = AugmentComponent;
	GetWorld()->GetTimerManager().SetTimer(TimeoutHandle, FTimerDelegate::CreateWeakLambda(this, [this, WeakAugment]()
	{
		UWHAugmentComponent* Augment = WeakAugment.Get();
		if (!Augment || (BonfireType == EWHBonfireType::StartAugment && !IsFloorPhase(GetWorld())))
		{
			return;
		}
		Augment->ForceSelectRandomPendingOffer();
	}), SelectSeconds, false);
}
