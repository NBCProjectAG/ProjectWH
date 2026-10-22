#include "WHLobbyViewModel.h"
#include "WHPartyMemberViewModel.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "WH/Characters/WHHeroData.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Core/Session/WHSessionSubsystem.h"
#include "WH/Core/Session/WHSessionTypes.h"
#include "WH/Lobby/WHLobbyPlayerController.h"
#include "WH/Lobby/WHLobbyPlayerState.h"

#define LOCTEXT_NAMESPACE "WHLobby"

void UWHLobbyViewModel::Bind(APlayerController* InController)
{
	Super::Bind(InController);
	if (!InController)
	{
		return;
	}

	UGameplayMessageSubsystem& MessageSubsystem = UGameplayMessageSubsystem::Get(InController);
	MembersListener = MessageSubsystem.RegisterListener(WHMessageTags::Lobby_MembersChanged, this, &ThisClass::HandleMembersChanged);
	ReadyListener = MessageSubsystem.RegisterListener(WHMessageTags::Lobby_ReadyChanged, this, &ThisClass::HandleReadyChanged);
	Refresh();
}

void UWHLobbyViewModel::Unbind()
{
	MembersListener.Unregister();
	ReadyListener.Unregister();
	Super::Unbind();
}

void UWHLobbyViewModel::HandleMembersChanged(FGameplayTag Channel, const FWHLobbyMembersChangedMessageStruct& Message)
{
	Refresh();
}

void UWHLobbyViewModel::HandleReadyChanged(FGameplayTag Channel, const FWHLobbyReadyChangedMessageStruct& Message)
{
	Refresh();
}

FText UWHLobbyViewModel::GetHeroName(const FPrimaryAssetId& HeroId)
{
	if (!HeroId.IsValid())
	{
		return FText::GetEmpty();
	}

	UAssetManager& AssetManager = UAssetManager::Get();
	if (const UWHHeroData* HeroData = AssetManager.GetPrimaryAssetObject<UWHHeroData>(HeroId))
	{
		return HeroData->DisplayName;
	}

	// 이름만 보면 되므로 번들 없이 정의 에셋만
	if (!RequestedHeroes.Contains(HeroId))
	{
		RequestedHeroes.Add(HeroId);
		AssetManager.LoadPrimaryAsset(HeroId, {}, FStreamableDelegate::CreateWeakLambda(this, [this]() { Refresh(); }));
	}
	return FText::GetEmpty();
}

void UWHLobbyViewModel::Refresh()
{
	const APlayerController* PC = GetController();
	const UWorld* World = PC ? PC->GetWorld() : nullptr;
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	if (!GameState)
	{
		return;
	}

	// 방장 먼저, 나머지는 입장 순서
	TArray<const AWHLobbyPlayerState*> LobbyMembers;
	for (const APlayerState* PS : GameState->PlayerArray)
	{
		const AWHLobbyPlayerState* LobbyPS = Cast<AWHLobbyPlayerState>(PS);
		if (IsValid(LobbyPS) && !LobbyPS->IsActorBeingDestroyed())
		{
			LobbyMembers.Add(LobbyPS);
		}
	}
	if (LobbyMembers.IsEmpty())
	{
		return;
	}
	LobbyMembers.StableSort([](const AWHLobbyPlayerState& A, const AWHLobbyPlayerState& B)
	{
		return A.IsHost() != B.IsHost() ? A.IsHost() : A.GetPlayerId() < B.GetPlayerId();
	});

	const UWHSessionSubsystem* Sessions = PC->GetGameInstance() ? PC->GetGameInstance()->GetSubsystem<UWHSessionSubsystem>() : nullptr;
	const int32 CardCount = FMath::Max(LobbyMembers.Num(), Sessions ? Sessions->GetCurrentSessionMaxPlayers() : 0);
	const bool bCountChanged = Members.Num() != CardCount;
	while (Members.Num() < CardCount)
	{
		Members.Add(NewObject<UWHPartyMemberViewModel>(this));
	}
	Members.SetNum(CardCount);

	bool bOthersReady = true;
	for (int32 Index = 0; Index < Members.Num(); ++Index)
	{
		if (!LobbyMembers.IsValidIndex(Index))
		{
			Members[Index]->SetEmpty();
			continue;
		}
		const AWHLobbyPlayerState* Member = LobbyMembers[Index];
		Members[Index]->SetMember(Member->GetPlayerName(), Member->IsHost(), !Member->IsHost() && Member->IsReady(), GetHeroName(Member->GetHeroId()));
		bOthersReady &= Member->IsReady();
	}
	if (bCountChanged)
	{
		UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Members);
	}

	const AWHLobbyPlayerState* Own = PC->GetPlayerState<AWHLobbyPlayerState>();
	if (!Own)
	{
		return;
	}
	if (Own->IsHost())
	{
		UE_MVVM_SET_PROPERTY_VALUE(ReadyButtonText, LOCTEXT("Start", "등반 시작"));
		UE_MVVM_SET_PROPERTY_VALUE(bReadyEnabled, bOthersReady);
		UE_MVVM_SET_PROPERTY_VALUE(bReadyPressed, false);
	}
	else
	{
		UE_MVVM_SET_PROPERTY_VALUE(ReadyButtonText, Own->IsReady() ? LOCTEXT("CancelReady", "준비 취소") : LOCTEXT("Ready", "준비 완료"));
		UE_MVVM_SET_PROPERTY_VALUE(bReadyEnabled, true);
		UE_MVVM_SET_PROPERTY_VALUE(bReadyPressed, Own->IsReady());
	}
}

void UWHLobbyViewModel::PressReady()
{
	AWHLobbyPlayerController* PC = Cast<AWHLobbyPlayerController>(GetController());
	const AWHLobbyPlayerState* Own = PC ? PC->GetPlayerState<AWHLobbyPlayerState>() : nullptr;
	if (!Own)
	{
		return;
	}

	if (Own->IsHost())
	{
		PC->RequestStartRun();
	}
	else
	{
		PC->RequestSetReady(!Own->IsReady());
	}
}

void UWHLobbyViewModel::Leave()
{
	if (AWHLobbyPlayerController* PC = Cast<AWHLobbyPlayerController>(GetController()))
	{
		PC->RequestLeave();
	}
}

#undef LOCTEXT_NAMESPACE
