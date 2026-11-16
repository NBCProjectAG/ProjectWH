#pragma once

#include "CoreMinimal.h"
#include "NativeGameplayTags.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "WH/Core/Flow/WHRunPhaseTypes.h"

/**
 * GMR(GameplayMessageRouter) 채널 태그 모음. 전체 명세는 ProjectWH-Docs/gameplay/GMR_MESSAGE_SPEC.md.
 *
 * GMR은 머신 로컬이다 — 브로드캐스트한 그 프로세스 안의 리스너에게만 간다. 서버 이벤트를 클라이언트
 * UI가 받으려면 발행 지점이 반드시 클라이언트에서도 실행되는 곳(OnRep, Multicast, Client RPC)이어야 한다.
 */
namespace WHMessageTags
{
	// Frontend / Tutorial (클라이언트 로컬)
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Frontend_PhaseChanged);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Tutorial_ProgressChanged);	// 서버 Client RPC를 받은 로컬 플레이어 클라이언트

	// Session / Lobby
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Session_StateChanged);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Session_CreateCompleted);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Session_FindCompleted);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Session_JoinCompleted);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Session_Terminated);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Session_ToastRequested);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Lobby_ReadyChanged);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Lobby_AllReady);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Lobby_MembersChanged);	// 각 머신 로컬
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Party_BoardOpened);		// 클라 로컬

	// Loading (클라이언트 로컬)
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Loading_Started);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Loading_Finished);

	// Run (서버 권위, 클라이언트는 OnRep/Multicast에서 수신)
	// PhaseChanged는 항상 페이즈별 자식 채널(Message.Run.PhaseChanged.Bonfire 등)로 발행된다.
	// 모든 페이즈를 받고 싶으면 부모 채널을 PartialMatch로 구독할 것.
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Run_PhaseChanged);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Run_PhaseChanged_Staging);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Run_PhaseChanged_Floor);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Run_PhaseChanged_Bonfire);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Run_PhaseChanged_RunResult);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Run_PayloadUpdated);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Run_PlayerDied);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Run_PlayerRejoined);

	// Character (서버 전용)
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Character_DeathPrevented);

	// Room (서버 전용)
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Room_Entered);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Room_Started);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Room_Cleared);

	// Map (각 머신 로컬: 서버는 값을 바꿀 때, 클라는 OnRep에서)
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Map_Updated);

	// Record
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Stat_Report);				// 서버 전용
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Record_ResultReady);		// 클라 로컬
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Record_ArchiveOpened);	// 클라 로컬

	// Augment
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Augment_Selected);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Augment_OfferReceived);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Augment_ElementSelectionPrompted);

	// Interaction (로컬 플레이어 클라이언트)
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Interaction_FocusChanged);

	// Combat (서버 Client RPC를 받은 로컬 플레이어 클라이언트)
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_TextShown);
	// Combat (서버 전용)
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_HitDealt);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_LockOnChanged);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_Collapsed);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_MonsterDied);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_Dashed);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_PerfectDodged);

	// Loot (서버 권위, 클라이언트는 OnRep에서 수신)
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Loot_AllLooted);

	// Economy (로컬 플레이어 클라이언트)
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Gold_Changed);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Merchant_Opened);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Gold_NotEnough);
	PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Inventory_Full);

	/** EWHRunPhaseType -> Message.Run.PhaseChanged.<Phase>. None은 부모 채널 그대로 반환. */
	PROJECTWH_API FGameplayTag GetRunPhaseChangedTag(EWHRunPhaseType Phase);

	/** 월드에 GMR 인스턴스가 있을 때만 브로드캐스트 (게임 인스턴스 종료 중 호출 방어). */
	template <typename FMessageStructType>
	void Broadcast(const UObject* WorldContextObject, FGameplayTag Channel, const FMessageStructType& Message)
	{
		if (UGameplayMessageSubsystem::HasInstance(WorldContextObject))
		{
			UGameplayMessageSubsystem::Get(WorldContextObject).BroadcastMessage(Channel, Message);
		}
	}
}
