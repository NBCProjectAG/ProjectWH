#pragma once

#include "CoreMinimal.h"
#include "WH/Core/Flow/WHRunStateBase.h"
#include "WH/Interaction/WHBonfire.h"
#include "WHRunState_Bonfire.generated.h"

class AActor;

/**
 * 화톳불 방 (BONFIRE_FLOW.md §3). 트롤링 방지가 목적인 규칙들:
 * - 진입 즉시 사망자 부활 (누구의 상호작용에도 의존하지 않음)
 * - 증강 후보는 진입 시 전원 굴려 둔다. 화톳불 상호작용 → 휴식(체력 회복) + 카드 열림, 연 뒤 AugmentSelectSeconds 안에 고르기
 * - 포탈은 누군가 화톳불과 한 번 상호작용해야 열린다. 출발 = 접속자 전원 찬성 투표 (반대 → 종료 + 쿨다운)
 * - 방 제한 시간(BonfireMaxStaySeconds)이 지나면 붕괴 연출(BonfireCollapseSeconds) 후 강제로 다음 층
 * - 떠날 때 안 고른 증강은 후보 중 무작위 적용
 * 튜닝 값은 전부 AWHGameMode (BP_WHGameMode에서 변경).
 */
UCLASS()
class PROJECTWH_API UWHRunState_Bonfire : public UWHRunStateBase
{
	GENERATED_BODY()

public:
	virtual EWHRunPhaseType GetPhaseType() const override { return EWHRunPhaseType::Bonfire; }
	virtual void OnEnterState(AWHGameState* InGameState) override;
	virtual void OnUpdateState(float DeltaTime) override;
	virtual void GetReplicatedPayload(FWHRunPhasePayloadStruct& OutPayload) const override;

	virtual void OnBonfireInteracted(APlayerState* Player) override;
	virtual void OnPortalVoteRequested(APlayerState* Player) override;
	virtual void OnPortalVote(APlayerState* Player, bool bAgree) override;
	virtual void OnPlayerLeft() override;

	/** 진입 직후 UWHRunState_Floor가 호출: 사망자를 방에 처음 들어온 사람 근처에서 부활. 부활한 사람이 있으면 부활 컷신. */
	void BeginRoom(const AActor* FirstEntrant, AWHBonfire* InBonfire);

private:
	void PlayCutsceneForAll(EWHBonfireCutsceneType Type) const;
	void StartCollapse();
	void EndVote(bool bStartCooldown);
	void ForceSelectAllPendingOffers();
	void LeaveBonfire();

	/** 이 방의 화톳불 (컷신 시퀀스/원점) */
	TWeakObjectPtr<AWHBonfire> Bonfire;

	float RoomEndTimeSeconds = -1.0f;
	bool bCollapsing = false;
	float CollapseEndTimeSeconds = -1.0f;

	bool bPortalOpen = false;
	bool bVoteInProgress = false;
	float VoteCooldownEndTimeSeconds = -1.0f;
	TSet<TWeakObjectPtr<APlayerState>> AgreedPlayers;

	/** 카드를 연 플레이어 → 선택 마감 시각 */
	TMap<TWeakObjectPtr<APlayerState>, float> OfferEndTimes;
};
