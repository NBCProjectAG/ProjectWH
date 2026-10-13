#pragma once

#include "CoreMinimal.h"
#include "WHMonsterPoisonSettings.h"

// One poison kind on one target. Snapshot its settings on first application.
struct FWHMonsterPoisonState
{
	FWHMonsterPoisonSettings Settings;

	int32 Stacks = 1;
	float TickDamage = 0.f;
	double ExpiresAt = 0.0;
	double NextTickAt = 0.0;

	void Start(double Now, float Health, float MaxHealth, const FWHMonsterPoisonSettings& InSettings)
	{
		Settings = InSettings;
		Stacks = 1;
		const float Snapshot = Settings.DamageBasis == EWHMonsterPoisonDamageBasis::InitialMaxHealth ? MaxHealth : Health;
		TickDamage = Settings.DamageBasis == EWHMonsterPoisonDamageBasis::FlatPerTick
			? Settings.FlatTickDamage : FMath::Max(0.f, Snapshot) * Settings.TickFraction;
		ExpiresAt = Now + Settings.Duration;
		NextTickAt = Now + Settings.Interval;
	}

	bool Refresh(double Now)
	{
		ExpiresAt = Now + Settings.Duration;
		Stacks = FMath::Min(Stacks + 1, Settings.MaxStacks);
		return Settings.bBurstAtMaxStacks && Stacks >= Settings.MaxStacks;
	}

	bool ConsumeTick(double Now)
	{
		// Include the fifth tick at the expiration boundary, even on a late frame.
		if (NextTickAt > FMath::Min(Now, ExpiresAt) + 0.0001)
		{
			return false;
		}
		NextTickAt += Settings.Interval;
		return true;
	}

	bool HasExpired(double Now) const { return Now >= ExpiresAt; }
};
