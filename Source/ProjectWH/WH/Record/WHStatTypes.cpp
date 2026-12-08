#include "WHStatTypes.h"

namespace WHStats
{
	bool IsMaxStat(EWHStatType Type)
	{
		return Type == EWHStatType::MaxHitDealt || Type == EWHStatType::MaxHitTaken;
	}

	bool TracksBestInRun(EWHStatType Type)
	{
		switch (Type)
		{
		case EWHStatType::MonstersKilled:
		case EWHStatType::BossesKilled:
		case EWHStatType::DamageDealt:
		case EWHStatType::MaxHitDealt:
		case EWHStatType::DamageTaken:
		case EWHStatType::MaxHitTaken:
		case EWHStatType::HealthHealed:
		case EWHStatType::BasicAttacksUsed:
		case EWHStatType::Skill1Used:
		case EWHStatType::Skill2Used:
		case EWHStatType::DashesUsed:
		case EWHStatType::DodgesUsed:
		case EWHStatType::PerfectDodges:
		case EWHStatType::ParryOpportunities:
		case EWHStatType::ParriesSucceeded:
		case EWHStatType::TrapsTriggered:
		case EWHStatType::FloorsReached:
		case EWHStatType::RoomsCleared:
		case EWHStatType::PlaySeconds:
		case EWHStatType::ChestsOpened:
		case EWHStatType::GoldEarned:
		case EWHStatType::RelicsAcquired:
		case EWHStatType::EquipmentAcquired:
		case EWHStatType::ConsumablesAcquired:
		case EWHStatType::ConsumablesUsed:
			return true;
		default:
			return false;
		}
	}

	bool IsRunCountStat(EWHStatType Type)
	{
		return Type >= EWHStatType::RunsPlayed && Type < EWHStatType::Count;
	}

	FName ToName(EWHStatType Type)
	{
		static const UEnum* Enum = StaticEnum<EWHStatType>();
		return FName(Enum->GetNameStringByValue(static_cast<int64>(Type)));
	}
}
