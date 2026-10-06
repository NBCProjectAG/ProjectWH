#include "WHPartyViewModel.h"
#include "WHCharacterStatusViewModel.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "WH/Core/Flow/WHRunPhaseTypes.h"
#include "WH/Core/Message/WHMessageTags.h"

UWHPartyViewModel::UWHPartyViewModel()
{
	Member1 = CreateDefaultSubobject<UWHCharacterStatusViewModel>(TEXT("Member1"));
	Member2 = CreateDefaultSubobject<UWHCharacterStatusViewModel>(TEXT("Member2"));
}

void UWHPartyViewModel::Bind(APlayerController* InController)
{
	Super::Bind(InController);
	if (InController && UGameplayMessageSubsystem::HasInstance(InController))
	{
		UGameplayMessageSubsystem& MessageSubsystem = UGameplayMessageSubsystem::Get(InController);
		PayloadListener = MessageSubsystem.RegisterListener(WHMessageTags::Run_PayloadUpdated, this, &ThisClass::HandlePayloadUpdated);
		PlayerDiedListener = MessageSubsystem.RegisterListener(WHMessageTags::Run_PlayerDied, this, &ThisClass::HandlePlayerMessage);
		PlayerRejoinedListener = MessageSubsystem.RegisterListener(WHMessageTags::Run_PlayerRejoined, this, &ThisClass::HandlePlayerMessage);
	}
	RefreshRoster();
}

void UWHPartyViewModel::Unbind()
{
	PayloadListener.Unregister();
	PlayerDiedListener.Unregister();
	PlayerRejoinedListener.Unregister();
	ClearMembers();
	Super::Unbind();
}

void UWHPartyViewModel::HandlePayloadUpdated(FGameplayTag Channel, const FWHRunPhasePayloadStruct& Payload)
{
	RefreshRoster();
}

void UWHPartyViewModel::HandlePlayerMessage(FGameplayTag Channel, const FWHRunPlayerMessageStruct& Message)
{
	RefreshRoster();
}

void UWHPartyViewModel::HandlePawnSet(APlayerState* Player, APawn* NewPawn, APawn* OldPawn)
{
	for (int32 Index = 0; Index < MaxMembers; ++Index)
	{
		if (MemberPlayerStates[Index].Get() == Player)
		{
			GetMember(Index)->SetPawn(NewPawn);
		}
	}
}

void UWHPartyViewModel::RefreshRoster()
{
	const APlayerController* PC = GetController();
	const UWorld* World = PC ? PC->GetWorld() : nullptr;
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;

	TArray<APlayerState*> Others;
	if (GameState)
	{
		for (APlayerState* PlayerState : GameState->PlayerArray)
		{
			if (PlayerState && PlayerState != PC->PlayerState && !PlayerState->IsInactive())
			{
				Others.Add(PlayerState);
			}
		}
	}

	for (int32 Index = 0; Index < MaxMembers; ++Index)
	{
		APlayerState* NewPlayerState = Others.IsValidIndex(Index) ? Others[Index] : nullptr;
		UWHCharacterStatusViewModel* Member = GetMember(Index);

		if (MemberPlayerStates[Index].Get() != NewPlayerState)
		{
			if (APlayerState* OldPlayerState = MemberPlayerStates[Index].Get())
			{
				OldPlayerState->OnPawnSet.RemoveDynamic(this, &ThisClass::HandlePawnSet);
			}
			MemberPlayerStates[Index] = NewPlayerState;
			if (NewPlayerState)
			{
				NewPlayerState->OnPawnSet.AddUniqueDynamic(this, &ThisClass::HandlePawnSet);
			}
			Member->SetPawn(NewPlayerState ? NewPlayerState->GetPawn() : nullptr);
		}

		// 이름은 늦게 복제될 수 있어서 매번 맞춘다
		Member->SetPlayerName(NewPlayerState ? FText::FromString(NewPlayerState->GetPlayerName()) : FText::GetEmpty());
		SetHasMember(Index, NewPlayerState != nullptr);
	}
}

void UWHPartyViewModel::ClearMembers()
{
	for (int32 Index = 0; Index < MaxMembers; ++Index)
	{
		if (APlayerState* PlayerState = MemberPlayerStates[Index].Get())
		{
			PlayerState->OnPawnSet.RemoveDynamic(this, &ThisClass::HandlePawnSet);
		}
		MemberPlayerStates[Index].Reset();
		GetMember(Index)->SetPawn(nullptr);
		SetHasMember(Index, false);
	}
}

UWHCharacterStatusViewModel* UWHPartyViewModel::GetMember(int32 Index) const
{
	return Index == 0 ? Member1.Get() : Member2.Get();
}

void UWHPartyViewModel::SetHasMember(int32 Index, bool bHas)
{
	const ESlateVisibility NewVisibility = bHas ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
	if (Index == 0)
	{
		UE_MVVM_SET_PROPERTY_VALUE(Member1Visibility, NewVisibility);
	}
	else
	{
		UE_MVVM_SET_PROPERTY_VALUE(Member2Visibility, NewVisibility);
	}
}
