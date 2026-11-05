#pragma once

#include "CoreMinimal.h"
#include "WHMonsterPoisonSettings.h"

// 대상 하나에 걸린 독 한 종류의 상태. 최초 적용 시 설정과 체력 기준 저장
struct FWHMonsterPoisonState
{
	FWHMonsterPoisonSettings Settings;

	int32 Stacks = 1;
	float TickDamage = 0.f;
	double ExpiresAt = 0.0;
	double NextTickAt = 0.0;

	// 최초 체력 기준 독은 피해량을 저장. 현재 체력 기준 독은 실제 피해 직전에 다시 계산한다.
	void Start(double Now, float Health, float MaxHealth, const FWHMonsterPoisonSettings& InSettings, int32 InitialStacks = 1)
	{
		Settings = InSettings;
		Stacks = FMath::Clamp(InitialStacks, 1, Settings.MaxStacks);
		const float Snapshot = Settings.DamageBasis == EWHMonsterPoisonDamageBasis::InitialMaxHealth ? MaxHealth : Health;
		TickDamage = Settings.DamageBasis == EWHMonsterPoisonDamageBasis::FlatPerTick
			? Settings.FlatTickDamage : FMath::Max(0.f, Snapshot) * Settings.TickFraction;
		ExpiresAt = Now + Settings.Duration;
		NextTickAt = Now + Settings.Interval;
	}

	// 재적중 시 중첩과 만료 시각만 갱신. 피해량/설정/다음 피해 시각은 유지
	// true를 반환하면 호출한 쪽에서 최대 중첩 폭발 처리
	bool Refresh(double Now, int32 AddedStacks = 1)
	{
		if (AddedStacks <= 0) return false;
		ExpiresAt = Now + Settings.Duration;
		Stacks += FMath::Min(AddedStacks, Settings.MaxStacks - Stacks);
		return Settings.bBurstAtMaxStacks && Stacks >= Settings.MaxStacks;
	}

	// 부패 독은 회복이나 다른 피해로 바뀐 체력까지 반영한다. 밀린 틱도 한 번씩 다시 계산한다.
	float GetTickDamage(float CurrentHealth) const
	{
		return Settings.DamageBasis == EWHMonsterPoisonDamageBasis::CurrentHealthPerTick
			? FMath::Max(0.f, CurrentHealth) * Settings.TickFraction : TickDamage;
	}

	bool ConsumeTick(double Now)
	{
		// 만료 시각의 마지막 피해도 포함. 프레임이 늦어져도 누락하지 않음
		if (NextTickAt > FMath::Min(Now, ExpiresAt) + 0.0001)
		{
			return false;
		}
		NextTickAt += Settings.Interval;
		return true;
	}

	bool HasExpired(double Now) const { return Now >= ExpiresAt; }
};
