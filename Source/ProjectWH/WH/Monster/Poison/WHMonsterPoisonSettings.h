#pragma once

#include "CoreMinimal.h"
#include "WHMonsterPoisonSettings.generated.h"

UENUM(BlueprintType)
enum class EWHMonsterPoisonDamageBasis : uint8
{
	InitialCurrentHealth, // 최초 적용 당시 현재 체력 기준
	InitialMaxHealth, // 최초 적용 당시 최대 체력 기준
	FlatPerTick, // 체력 비율 대신 틱마다 고정 피해
	CurrentHealthPerTick // 매 틱 피해 직전의 현재 체력 기준. 기존 열거값 보존을 위해 끝에 추가
};

// 독 종류별 기본 설정. 실제 중첩과 남은 시간은 WHMonsterPoisonState에서 관리
// 같은 PoisonId는 시전자나 스킬이 달라도 합산. 별개의 독이면 다른 ID 사용
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHMonsterPoisonSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison")
	FName PoisonId = NAME_None; // None이면 적용 불가. 예: GoblinShaman, ZombiePoison
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(ClampMin="0.01"))
	float Duration = 5.f; // 지속 시간(초). 재적중하면 이 시간만큼 다시 갱신
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(ClampMin="0.01"))
	float Interval = 1.f; // 피해 간격(초). 첫 피해는 적용 후 이 시간이 지나면 발생
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison")
	EWHMonsterPoisonDamageBasis DamageBasis = EWHMonsterPoisonDamageBasis::InitialCurrentHealth;
	// 틱 1회당 체력 비율. 0.04 = 최초 체력의 4%, 1초 간격 5초면 총 20%
	// CurrentHealthPerTick이면 매 틱 현재 체력으로 다시 계산. FlatPerTick에서는 사용하지 않음
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(ClampMin="0"))
	float TickFraction = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(ClampMin="0"))
	float FlatTickDamage = 0.f; // FlatPerTick일 때 틱 1회당 피해량
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(ClampMin="1"))
	int32 MaxStacks = 10; // 중첩 상한. 중첩 수가 늘어도 지속 피해량은 증가하지 않음
	// true면 최대 중첩 도달 시 폭발하고 해당 독 제거
	// false면 최대 중첩을 유지하면서 지속 시간만 갱신
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison")
	bool bBurstAtMaxStacks = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(ClampMin="0", ClampMax="1"))
	float BurstMaxHealthFraction = 0.f; // 폭발 시점 최대 체력 비율. 0.9 = 90%
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(ClampMin="0", ClampMax="1"))
	float SlowFraction = 0.f; // 감속 비율. 0.2 = 20%, 같은 독 중첩으로는 증가하지 않음

	// 공격속도 감소 비율. 0.3이면 공속 30% 감소. 기존 독은 0이라 공속을 바꾸지 않는다.
	// 같은 독에 다시 맞아도 감속은 중첩하지 않고 지속 시간만 갱신한다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(ClampMin="0", ClampMax="0.9"))
	float AttackSlowFraction = 0.f;

	// ID와 수치 검사. Interval은 Duration 이하, 감속/폭발 비율은 0~1
	bool IsValid() const
	{
		return !PoisonId.IsNone() && FMath::IsFinite(Duration) && Duration >= .01f
			&& FMath::IsFinite(Interval) && Interval >= .01f && Interval <= Duration
			&& FMath::IsFinite(TickFraction) && TickFraction >= 0.f
			&& FMath::IsFinite(FlatTickDamage) && FlatTickDamage >= 0.f && MaxStacks >= 1
			&& FMath::IsFinite(BurstMaxHealthFraction) && BurstMaxHealthFraction >= 0.f && BurstMaxHealthFraction <= 1.f
			&& FMath::IsFinite(SlowFraction) && SlowFraction >= 0.f && SlowFraction <= 1.f
			&& FMath::IsFinite(AttackSlowFraction) && AttackSlowFraction >= 0.f && AttackSlowFraction <= .9f;
	}
};
