#include "WHMessageTags.h"

namespace WHMessageTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Frontend_PhaseChanged, "Message.Frontend.PhaseChanged", "Client-local frontend phase changed (FWHFrontendPhaseChangedStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Tutorial_ProgressChanged, "Message.Tutorial.ProgressChanged", "Local player's tutorial step/count changed (FWHTutorialProgressStruct)");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Session_StateChanged, "Message.Session.StateChanged", "Session matching FSM state changed (FWHSessionStateChangedMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Session_CreateCompleted, "Message.Session.CreateCompleted", "CreateSession finished (FWHSessionResultMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Session_FindCompleted, "Message.Session.FindCompleted", "FindSessions finished (FWHSessionFindCompletedMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Session_JoinCompleted, "Message.Session.JoinCompleted", "JoinSession finished, success or failure (FWHSessionResultMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Session_Terminated, "Message.Session.Terminated", "Session ended by host or connection lost (FWHSessionResultMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Session_ToastRequested, "Message.Session.ToastRequested", "Session wants a toast shown to the local player (FWHSessionResultMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Lobby_ReadyChanged, "Message.Lobby.ReadyChanged", "A lobby member toggled ready (FWHLobbyReadyChangedMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Lobby_AllReady, "Message.Lobby.AllReady", "All lobby members ready, departing to dedicated server (FWHLobbyReadyChangedMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Lobby_MembersChanged, "Message.Lobby.MembersChanged", "Local on every machine: a lobby member joined/left or its host flag, name or hero changed (FWHLobbyMembersChangedMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Party_BoardOpened, "Message.Party.BoardOpened", "Client-local: player opened the hub party board (FWHPartyBoardOpenedMessageStruct)");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Loading_Started, "Message.Loading.Started", "Loading screen shown for a level transition (FWHLoadingMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Loading_Finished, "Message.Loading.Finished", "Loading screen hidden (FWHLoadingMessageStruct)");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Run_PhaseChanged, "Message.Run.PhaseChanged", "Parent channel of per-phase run change messages; listen with PartialMatch (FWHRunPhaseChangedMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG(Run_PhaseChanged_Staging, "Message.Run.PhaseChanged.Staging");
	UE_DEFINE_GAMEPLAY_TAG(Run_PhaseChanged_Floor, "Message.Run.PhaseChanged.Floor");
	UE_DEFINE_GAMEPLAY_TAG(Run_PhaseChanged_Bonfire, "Message.Run.PhaseChanged.Bonfire");
	UE_DEFINE_GAMEPLAY_TAG(Run_PhaseChanged_RunResult, "Message.Run.PhaseChanged.RunResult");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Run_PayloadUpdated, "Message.Run.PayloadUpdated", "Current run phase payload (timer/ready list) updated (FWHRunPhasePayloadStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Run_PlayerDied, "Message.Run.PlayerDied", "A player character died (FWHRunPlayerMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Run_PlayerRejoined, "Message.Run.PlayerRejoined", "A dead player rejoined from spectate (FWHRunPlayerMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Character_DeathPrevented, "Message.Character.DeathPrevented", "Server only: lethal damage was negated by State.Buff.Revive; item side consumes the relic (FWHRunPlayerMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Room_Entered, "Message.Room.Entered", "Server only: a player entered a PCG room (FWHRoomEnteredMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Room_Started, "Message.Room.Started", "Server only: the party is in and the room's clear rule started (FWHRoomMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Room_Cleared, "Message.Room.Cleared", "Server only: a room completed with a result (FWHRoomMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Map_Updated, "Message.Map.Updated", "Machine-local: floor map graph or party progress changed (FWHFloorMapUpdatedMessageStruct)");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Stat_Report, "Message.Stat.Report", "Server only: add to a player's run stat from another team's actor (trap, mimic, parry telegraph) (FWHStatReportMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Record_ResultReady, "Message.Record.ResultReady", "Client-local: run result screen data is ready (FWHRecordResultReadyMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Record_ArchiveOpened, "Message.Record.ArchiveOpened", "Client-local: player talked to the hub record keeper; open the archive window (FWHRecordArchiveOpenedMessageStruct)");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Augment_Selected, "Message.Augment.Selected", "UI -> augment component: player picked an augment node (FWHAugmentSelectedMessage)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Augment_OfferReceived, "Message.Augment.OfferReceived", "Owning client received augment candidates (FWHAugmentOfferMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Augment_ElementSelectionPrompted, "Message.Augment.ElementSelectionPrompted", "Owning client should open the element selection prompt (FWHAugmentOfferMessageStruct)");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Interaction_FocusChanged, "Message.Interaction.FocusChanged", "Local player's interaction target changed; show/hide the prompt (FWHInteractionFocusMessageStruct)");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Combat_TextShown, "Message.Combat.TextShown", "Local player should show a floating damage/heal number (FWHCombatTextMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Combat_HitDealt, "Message.Combat.HitDealt", "Server: a player damaged a monster (FWHHitDealtMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Combat_LockOnChanged, "Message.Combat.LockOnChanged", "Server: a player's lock-on target changed (FWHLockOnChangedMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Combat_Collapsed, "Message.Combat.Collapsed", "Server: a Cosmic collapse started (FWHCollapsedMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Combat_MonsterDied, "Message.Combat.MonsterDied", "Server: a monster died (FWHMonsterDiedMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Combat_Dashed, "Message.Combat.Dashed", "Server: a player dashed, once per chained dash (FWHDashedMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Combat_PerfectDodged, "Message.Combat.PerfectDodged", "Server: a player dodged an enemy attack (FWHPerfectDodgedMessageStruct)");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Loot_AllLooted, "Message.Loot.AllLooted", "Every connected player took their share of a corpse/chest; the owner decides removal (FWHLootAllLootedMessageStruct)");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Gold_Changed, "Message.Gold.Changed", "Local player's gold changed (FWHGoldChangedMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Merchant_Opened, "Message.Merchant.Opened", "Local player opened a merchant; show the shop UI (FWHMerchantOpenedMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Gold_NotEnough, "Message.Gold.NotEnough", "Local player tried to buy without enough gold (FWHGoldNotEnoughMessageStruct)");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Inventory_Full, "Message.Inventory.Full", "Item could not fit into the local player's inventory (FWHInventoryFullMessageStruct)");

	FGameplayTag GetRunPhaseChangedTag(EWHRunPhaseType Phase)
	{
		switch (Phase)
		{
		case EWHRunPhaseType::Staging:         return Run_PhaseChanged_Staging;
		case EWHRunPhaseType::Floor:           return Run_PhaseChanged_Floor;
		case EWHRunPhaseType::Bonfire:         return Run_PhaseChanged_Bonfire;
		case EWHRunPhaseType::RunResult:       return Run_PhaseChanged_RunResult;
		default:                               return Run_PhaseChanged;
		}
	}
}
