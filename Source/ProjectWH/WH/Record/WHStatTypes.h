#pragma once

#include "CoreMinimal.h"
#include "WHStatTypes.generated.h"

/**
 * 통계 종류 (RECORDS.md §3). 모두 "나 개인" 기준.
 * 새 통계 = 여기에 한 줄 + 수집 지점에서 AWHPlayerState::AddStat / MaxStat 한 번. 세이브에는 이름으로 저장되므로 순서를 바꿔도 된다.
 * 한 판 값은 서버가 PlayerState에서 세고, 판이 끝나면 각 클라가 자기 세이브에 누적한다.
 */
UENUM(BlueprintType)
enum class EWHStatType : uint8
{
	// 전투
	MonstersKilled,
	BossesKilled,
	DamageDealt,
	MaxHitDealt,			// 한 방 최대 대미지 (Max)
	DamageTaken,
	MaxHitTaken,			// 한 방 최대 피격 대미지 (Max)
	HealthHealed,
	BasicAttacksUsed,
	Skill1Used,
	Skill2Used,
	DashesUsed,
	DodgesUsed,				// 회피 입력
	PerfectDodges,			// 저스트 회피 성공
	ParryOpportunities,		// 패링 기회 (몬스터 담당이 Message.Stat.Report로)
	ParriesSucceeded,
	TrapsTriggered,			// 레벨 담당이 Message.Stat.Report로

	// 생존
	Deaths,
	RevivesByRelic,
	RevivesAtBonfire,

	// 탐험
	FloorsReached,			// 이번 판에 들어간 층 수 (판최대 = 최고층)
	RoomsCleared,			// 돌파한 방
	PlaySeconds,			// 탐험 시간 (첫 층 시작 ~ 판 종료)
	MerchantsMet,
	ChestsOpened,
	MimicsMet,				// 미믹 담당이 Message.Stat.Report로

	// 경제 / 아이템
	GoldEarned,
	RelicsAcquired,
	EquipmentAcquired,
	ConsumablesAcquired,
	ConsumablesUsed,
	RelicsBought,
	EquipmentBought,
	ConsumablesBought,
	RelicsSold,
	EquipmentSold,
	ConsumablesSold,
	AugmentsAcquired,

	// 판 단위 (클라가 판 종료 저장 때 세는 누적 전용 값)
	RunsPlayed,
	RunsCleared,
	RunsPlayedSolo,
	RunsPlayedDuo,
	RunsPlayedTrio,
	RunsClearedSolo,
	RunsClearedDuo,
	RunsClearedTrio,

	Count UMETA(Hidden)
};

namespace WHStats
{
	constexpr int32 Num = static_cast<int32>(EWHStatType::Count);

	/** 한 번에 나온 값의 최대를 기록하는 통계 (합산하지 않음) */
	PROJECTWH_API bool IsMaxStat(EWHStatType Type);

	/** 판이 끝날 때 "한 판 최대 / 최고 기록"을 갱신하는 통계 (결과 화면 신기록 표시 대상) */
	PROJECTWH_API bool TracksBestInRun(EWHStatType Type);

	/** 판 단위 통계 — 서버가 세지 않고 클라가 판 종료 때 센다 */
	PROJECTWH_API bool IsRunCountStat(EWHStatType Type);

	/** 세이브 키 (enum 이름) */
	PROJECTWH_API FName ToName(EWHStatType Type);
}
