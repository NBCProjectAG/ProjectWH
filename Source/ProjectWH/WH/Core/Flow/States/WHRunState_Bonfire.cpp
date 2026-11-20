#include "WHRunState_Bonfire.h"
#include "WHRunState_Floor.h"
#include "WHRunState_RunResult.h"
#include "WH/Core/WHGameMode.h"
#include "WH/Core/WHGameState.h"
#include "WH/Core/WHPlayerController.h"
#include "WH/Core/Flow/WHRunStateManagerComponent.h"
#include "WH/Core/SaveGame/WHRunSaveGame.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/AbilitySystem/Component/WHAugmentComponent.h"
#include "WH/Record/WHRunRecordComponent.h"

namespace
{
	const AWHGameMode* GetWHGameMode(const AWHGameState* GS)
	{
		return GS ? GS->GetWorld()->GetAuthGameMode<AWHGameMode>() : nullptr;
	}

	UWHAugmentComponent* GetAugmentComponent(const APlayerState* PS)
	{
		const AWHCharacter* Character = PS ? Cast<AWHCharacter>(PS->GetPawn()) : nullptr;
		return Character ? Character->GetAugmentComponent() : nullptr;
	}
}

void UWHRunState_Bonfire::OnEnterState(AWHGameState* InGameState)
{
	Super::OnEnterState(InGameState);

	const AWHGameMode* GameMode = GetWHGameMode(InGameState);
	RoomEndTimeSeconds = GetServerTimeSeconds() + (GameMode ? GameMode->GetBonfireMaxStaySeconds() : 300.0f);

	// 후보는 상호작용과 무관하게 지금 굴려 둔다 — 한 번도 상호작용 안 한 사람도 떠날 때 이 후보에서 무작위 적용
	const int32 NumChoices = GameMode ? GameMode->GetAugmentChoiceCount() : 3;
	for (APlayerState* PS : InGameState->PlayerArray)
	{
		if (UWHAugmentComponent* AugmentComponent = GetAugmentComponent(PS))
		{
			AugmentComponent->ServerRollAugmentChoices(NumChoices);
		}
	}
}

void UWHRunState_Bonfire::BeginRoom(const AActor* FirstEntrant, AWHBonfire* InBonfire)
{
	Bonfire = InBonfire;

	AWHGameMode* GameMode = GetGameState()->GetWorld()->GetAuthGameMode<AWHGameMode>();
	if (GameMode && GameMode->RejoinDeadPlayers(FirstEntrant) > 0)
	{
		PlayCutsceneForAll(EWHBonfireCutsceneType::Revive);
	}

	// 솔로 중단 저장: 부활 뒤, 휴식·증강 선택 전. 후보는 시드로 뽑아 이어 해도 같은 카드
	if (GameMode)
	{
		GameMode->SaveRunCheckpoint(EWHRunCheckpointType::Bonfire);
	}
}

void UWHRunState_Bonfire::PlayCutsceneForAll(EWHBonfireCutsceneType Type) const
{
	// 각자 화면에서만 재생 — 서버 진행은 멈추지 않는다
	for (FConstPlayerControllerIterator It = GetGameState()->GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AWHPlayerController* PC = Cast<AWHPlayerController>(It->Get()))
		{
			PC->Client_PlayBonfireCutscene(Type, Bonfire.Get());
		}
	}
}

void UWHRunState_Bonfire::OnUpdateState(float DeltaTime)
{
	const float Now = GetServerTimeSeconds();

	if (bCollapsing)
	{
		if (Now >= CollapseEndTimeSeconds)
		{
			LeaveBonfire();
		}
		return;
	}

	// 카드를 연 뒤 제한 시간이 지난 사람은 후보 중 무작위
	for (const TPair<TWeakObjectPtr<APlayerState>, float>& Offer : OfferEndTimes)
	{
		UWHAugmentComponent* AugmentComponent = GetAugmentComponent(Offer.Key.Get());
		if (AugmentComponent && AugmentComponent->HasPendingOffer() && Now >= Offer.Value)
		{
			AugmentComponent->ForceSelectRandomPendingOffer();
		}
	}

	if (Now >= RoomEndTimeSeconds)
	{
		StartCollapse();
		return;
	}

	// 접속 중인 전원이 찬성하면 출발 (투표 중 나간 사람은 기다리지 않는다)
	if (bVoteInProgress)
	{
		for (APlayerState* PS : GetGameState()->PlayerArray)
		{
			if (PS && !AgreedPlayers.Contains(PS))
			{
				return;
			}
		}
		LeaveBonfire();
	}
}

void UWHRunState_Bonfire::GetReplicatedPayload(FWHRunPhasePayloadStruct& OutPayload) const
{
	OutPayload.PhaseEndTimeSeconds = bCollapsing ? CollapseEndTimeSeconds : RoomEndTimeSeconds;
	OutPayload.bPortalOpen = bPortalOpen;
	OutPayload.bVoteInProgress = bVoteInProgress;
	OutPayload.VoteCooldownEndTimeSeconds = VoteCooldownEndTimeSeconds;
	OutPayload.bCollapsing = bCollapsing;
	FillReadyPlayers(AgreedPlayers, OutPayload);
}

void UWHRunState_Bonfire::OnBonfireInteracted(APlayerState* Player)
{
	AWHCharacter* Character = Player ? Cast<AWHCharacter>(Player->GetPawn()) : nullptr;
	if (bCollapsing || !Character || Character->IsDead())
	{
		return;
	}

	// 휴식
	Character->RestoreFullHealth();

	// 증강 카드: 처음 열 때 마감 시각을 정한다. 다시 상호작용하면 같은 후보/같은 마감으로 다시 보여준다.
	UWHAugmentComponent* AugmentComponent = Character->GetAugmentComponent();
	if (AugmentComponent && AugmentComponent->HasPendingOffer())
	{
		const AWHGameMode* GameMode = GetWHGameMode(GetGameState());
		float* EndTime = OfferEndTimes.Find(Player);
		if (!EndTime)
		{
			EndTime = &OfferEndTimes.Add(Player, GetServerTimeSeconds() + (GameMode ? GameMode->GetAugmentSelectSeconds() : 30.0f));
		}
		AugmentComponent->ServerShowPendingOffer(*EndTime);
	}

	if (!bPortalOpen)
	{
		bPortalOpen = true;
		GetStateManager()->RefreshCurrentPhasePayload();
	}
}

void UWHRunState_Bonfire::OnPortalVoteRequested(APlayerState* Player)
{
	if (!Player || !bPortalOpen || bCollapsing || bVoteInProgress || GetServerTimeSeconds() < VoteCooldownEndTimeSeconds)
	{
		return;
	}

	bVoteInProgress = true;
	AgreedPlayers.Reset();
	AgreedPlayers.Add(Player); // 제안자는 찬성
	GetStateManager()->RefreshCurrentPhasePayload();
}

void UWHRunState_Bonfire::OnPortalVote(APlayerState* Player, bool bAgree)
{
	if (!Player || !bVoteInProgress)
	{
		return;
	}

	if (bAgree)
	{
		AgreedPlayers.Add(Player);
		GetStateManager()->RefreshCurrentPhasePayload();
	}
	else
	{
		EndVote(true);
	}
}

void UWHRunState_Bonfire::OnPlayerLeft()
{
	// 나간 사람의 찬성 표시를 투표 UI에서 지운다 (출발 판정은 OnUpdateState가 접속 중인 사람만 센다)
	if (bVoteInProgress)
	{
		GetStateManager()->RefreshCurrentPhasePayload();
	}
}

void UWHRunState_Bonfire::EndVote(bool bStartCooldown)
{
	bVoteInProgress = false;
	AgreedPlayers.Reset();
	if (bStartCooldown)
	{
		const AWHGameMode* GameMode = GetWHGameMode(GetGameState());
		VoteCooldownEndTimeSeconds = GetServerTimeSeconds() + (GameMode ? GameMode->GetPortalVoteCooldownSeconds() : 10.0f);
	}
	GetStateManager()->RefreshCurrentPhasePayload();
}

void UWHRunState_Bonfire::StartCollapse()
{
	bCollapsing = true;
	const AWHGameMode* GameMode = GetWHGameMode(GetGameState());
	CollapseEndTimeSeconds = GetServerTimeSeconds() + (GameMode ? GameMode->GetBonfireCollapseSeconds() : 5.0f);
	UE_LOG(LogTemp, Log, TEXT("[WHRunState_Bonfire] Room time over, collapsing"));
	PlayCutsceneForAll(EWHBonfireCutsceneType::Collapse);

	if (bVoteInProgress)
	{
		EndVote(false);
	}
	else
	{
		GetStateManager()->RefreshCurrentPhasePayload();
	}
}

void UWHRunState_Bonfire::ForceSelectAllPendingOffers()
{
	for (APlayerState* PS : GetGameState()->PlayerArray)
	{
		if (UWHAugmentComponent* AugmentComponent = GetAugmentComponent(PS))
		{
			AugmentComponent->ForceSelectRandomPendingOffer();
		}
	}
}

void UWHRunState_Bonfire::LeaveBonfire()
{
	ForceSelectAllPendingOffers();
	GetGameState()->GetRunRecordComponent()->HandleBonfireDeparted();

	const AWHGameMode* GameMode = GetWHGameMode(GetGameState());
	const bool bLastFloor = GameMode && GetGameState()->GetCurrentFloor() >= GameMode->GetTotalFloors();
	TransitionTo(bLastFloor ? UWHRunState_RunResult::StaticClass() : UWHRunState_Floor::StaticClass());
}
