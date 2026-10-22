#include "WHLobbyPlayerState.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Core/Session/WHSessionTypes.h"

void AWHLobbyPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWHLobbyPlayerState, bReady);
	DOREPLIFETIME(AWHLobbyPlayerState, bHost);
	DOREPLIFETIME(AWHLobbyPlayerState, HeroId);
}

void AWHLobbyPlayerState::BeginPlay()
{
	Super::BeginPlay();
	BroadcastMembersChanged();
}

void AWHLobbyPlayerState::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Destroyed에서 GameState 목록에서 이미 빠졌으므로 받는 쪽은 남은 목록만 본다
	BroadcastMembersChanged();
	Super::EndPlay(EndPlayReason);
}

void AWHLobbyPlayerState::OnRep_PlayerName()
{
	Super::OnRep_PlayerName();
	BroadcastMembersChanged();
}

void AWHLobbyPlayerState::SetHost()
{
	bHost = true;
	// 리슨서버 호스트는 OnRep이 안 불리므로 직접 발행
	BroadcastMembersChanged();
}

void AWHLobbyPlayerState::SetHeroId(const FPrimaryAssetId& InHeroId)
{
	HeroId = InHeroId;
	BroadcastMembersChanged();
}

void AWHLobbyPlayerState::OnRep_MemberInfo()
{
	BroadcastMembersChanged();
}

void AWHLobbyPlayerState::BroadcastMembersChanged()
{
	FWHLobbyMembersChangedMessageStruct Message;
	Message.PlayerState = this;
	WHMessageTags::Broadcast(this, WHMessageTags::Lobby_MembersChanged, Message);
}

void AWHLobbyPlayerState::SetReady(bool bInReady)
{
	if (!HasAuthority() || bReady == bInReady)
	{
		return;
	}

	bReady = bInReady;
	// 리슨서버 호스트는 OnRep이 안 불리므로 직접 발행
	BroadcastReadyChanged();
}

void AWHLobbyPlayerState::OnRep_Ready()
{
	BroadcastReadyChanged();
}

void AWHLobbyPlayerState::BroadcastReadyChanged()
{
	FWHLobbyReadyChangedMessageStruct Message;
	Message.PlayerState = this;
	Message.bReady = bReady;
	CountReadyPlayers(this, Message.ReadyCount, Message.TotalCount);
	WHMessageTags::Broadcast(this, WHMessageTags::Lobby_ReadyChanged, Message);
}

void AWHLobbyPlayerState::CountReadyPlayers(const UObject* WorldContextObject, int32& OutReadyCount, int32& OutTotalCount)
{
	OutReadyCount = 0;
	OutTotalCount = 0;

	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	if (!GameState)
	{
		return;
	}

	for (const APlayerState* PS : GameState->PlayerArray)
	{
		if (const AWHLobbyPlayerState* LobbyPS = Cast<AWHLobbyPlayerState>(PS))
		{
			++OutTotalCount;
			if (LobbyPS->IsReady())
			{
				++OutReadyCount;
			}
		}
	}
}
