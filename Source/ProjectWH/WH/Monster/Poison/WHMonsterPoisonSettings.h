#pragma once

#include "CoreMinimal.h"
#include "WHMonsterPoisonSettings.generated.h"

UENUM(BlueprintType)
enum class EWHMonsterPoisonDamageBasis : uint8
{
	InitialCurrentHealth UMETA(DisplayName="최초 적용 시 현재 체력"), // 최초 적용 당시 현재 체력 기준
	InitialMaxHealth UMETA(DisplayName="최초 적용 시 최대 체력"), // 최초 적용 당시 최대 체력 기준
	FlatPerTick UMETA(DisplayName="회당 고정 피해"), // 체력 비율 대신 틱마다 고정 피해
	CurrentHealthPerTick UMETA(DisplayName="매회 피해 직전 현재 체력") // 매 틱 피해 직전의 현재 체력 기준. 기존 열거값 보존을 위해 끝에 추가
};

// 독 종류별 기본 설정. 실제 중첩과 남은 시간은 WHMonsterPoisonState에서 관리
// 같은 PoisonId는 시전자나 스킬이 달라도 합산. 별개의 독이면 다른 ID 사용
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHMonsterPoisonSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(DisplayName="독 종류 ID", ToolTip="같은 ID의 독은 하나로 관리하고, 다른 ID의 독은 별도로 유지합니다. 비워 두면 적용되지 않습니다."))
	FName PoisonId = NAME_None; // None이면 적용 불가. 예: GoblinShaman, ZombiePoison
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(DisplayName="독 지속 시간", ToolTip="마지막 적용 후 독이 유지되는 시간입니다. 재적중하면 이 시간만큼 갱신됩니다.", ClampMin="0.01"))
	float Duration = 5.f; // 지속 시간(초). 재적중하면 이 시간만큼 다시 갱신
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(DisplayName="독 피해 간격", ToolTip="지속 독 피해를 주는 시간 간격입니다. 첫 피해는 적용 후 이 시간이 지나면 발생합니다. 직접 적중 간격과는 별개이며 지속 시간 이하로 설정해야 합니다.", ClampMin="0.01"))
	float Interval = 1.f; // 피해 간격(초). 첫 피해는 적용 후 이 시간이 지나면 발생
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(DisplayName="독 피해 계산 기준", ToolTip="최초 체력, 매 피해 시점의 현재 체력 또는 고정 피해 중 계산 기준을 선택합니다."))
	EWHMonsterPoisonDamageBasis DamageBasis = EWHMonsterPoisonDamageBasis::InitialCurrentHealth;
	// 틱 1회당 체력 비율. 0.04 = 최초 체력의 4%, 1초 간격 5초면 총 20%
	// CurrentHealthPerTick이면 매 틱 현재 체력으로 다시 계산. FlatPerTick에서는 사용하지 않음
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(DisplayName="회당 체력 피해 비율", ToolTip="독 피해 1회당 체력 비율입니다. 0.05는 5%입니다. 매회 현재 체력 기준이면 피해 직전 체력으로 다시 계산합니다. 고정 피해 모드에서는 사용하지 않습니다.", ClampMin="0"))
	float TickFraction = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(DisplayName="회당 고정 독 피해", ToolTip="피해 계산 기준이 고정 피해일 때 사용하는 독 피해 1회당 수치입니다.", ClampMin="0"))
	float FlatTickDamage = 0.f; // FlatPerTick일 때 틱 1회당 피해량
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(DisplayName="최대 독 중첩", ToolTip="같은 종류 독의 최대 중첩 수입니다. 중첩이 늘어도 지속 독 피해량은 증가하지 않습니다.", ClampMin="1"))
	int32 MaxStacks = 10; // 중첩 상한. 중첩 수가 늘어도 지속 피해량은 증가하지 않음
	// true면 최대 중첩 도달 시 폭발하고 해당 독 제거
	// false면 최대 중첩을 유지하면서 지속 시간만 갱신
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(DisplayName="최대 중첩 시 폭발", ToolTip="최대 중첩에 도달하면 폭발 피해를 주고 해당 독을 제거합니다. 끄면 지속 시간만 갱신하며 유지합니다."))
	bool bBurstAtMaxStacks = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(DisplayName="독 폭발 최대 체력 비율", ToolTip="최대 중첩 폭발 시 대상 최대 체력에 곱하는 피해 비율입니다. 0.1은 10%입니다.", ClampMin="0", ClampMax="1"))
	float BurstMaxHealthFraction = 0.f; // 폭발 시점 최대 체력 비율. 0.9 = 90%
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(DisplayName="이동속도 감소 비율", ToolTip="독에 걸린 동안의 이동속도 감소 비율입니다. 0.2는 20%, 0은 감소 없음입니다. 같은 독의 중첩으로는 증가하지 않습니다.", ClampMin="0", ClampMax="1"))
	float SlowFraction = 0.f; // 감속 비율. 0.2 = 20%, 같은 독 중첩으로는 증가하지 않음

	// 공격속도 감소 비율. 0.3이면 공속 30% 감소. 기존 독은 0이라 공속을 바꾸지 않는다.
	// 같은 독에 다시 맞아도 감속은 중첩하지 않고 지속 시간만 갱신한다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Poison", meta=(DisplayName="공격속도 속성 감소 비율", ToolTip="독에 걸린 동안 공격속도 속성에 적용하는 감소 비율입니다. 0.3은 30%입니다. 실제 모션 속도 반영은 공격 능력의 속성 사용 여부에 따릅니다.", ClampMin="0", ClampMax="0.9"))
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
