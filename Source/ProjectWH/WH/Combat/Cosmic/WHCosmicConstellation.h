#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "WH/Combat/WHProjectile.h"
#include "WHCosmicConstellation.generated.h"

class AWHCosmicCollapse;
class UNiagaraSystem;
class USoundAttenuation;
class USoundBase;

/**
 * AWHCosmicConstellation — 조합 c 별자리 처형 (스킬1 칸).
 * 반짝이 별 하나가 앞으로 날아가 진행 방향 SeekRadius 안의 적을 맞히고, 가까운 적으로 전이하며 선을 잇는다.
 * 별자리는 항상 StarCount개 별로 완성된다: 적이 모자라면 무리 뒤 하늘의 "허공의 별"이 남은 자리를 채운다.
 * 별이 하나 이어질 때마다 별자리의 적 전원 별가루 +1 (붕괴 안 함). 완성되면 허공의 별마다 차례로 적 전원에게
 * 별이 내리꽂히고(피해), 마지막 타격 뒤 별자리의 적 전원이 붕괴한다.
 * 서버가 시간표대로 진행하고 클라이언트에는 선·별·타격 연출만 멀티캐스트한다.
 * 투사체 생성 흐름(피해 GE·소스 태그)을 쓰려고 AWHProjectile을 상속하지만 움직이거나 부딪히지 않는다 (AWHCosmicBeam과 같은 방식).
 */
UCLASS()
class PROJECTWH_API AWHCosmicConstellation : public AWHProjectile
{
	GENERATED_BODY()

public:
	AWHCosmicConstellation();

protected:
	virtual void BeginPlay() override;

	/** 별자리 별 개수 (= 이어지는 적 최대 수, 전이는 이것 - 1번). 끝나면 적 전원 별가루가 이만큼 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation", meta = (ClampMin = "1"))
	int32 StarCount = 5;

	/** 첫 적을 찾는 사거리 (cm). 없으면 별은 여기까지 날아가 사라진다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation", meta = (ClampMin = "100.0", Units = "cm"))
	float Range = 2500.0f;

	/** 진행 방향 반경: 날아가는 선에서 옆으로 이만큼 안의 적을 맞힌다 (cm) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation", meta = (ClampMin = "1.0", Units = "cm"))
	float SeekRadius = 300.0f;

	/** 전이: 방금 이어진 적에서 이만큼 안의 가장 가까운 적으로 (cm) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation", meta = (ClampMin = "1.0", Units = "cm"))
	float HopRadius = 900.0f;

	/** 별이 날아가는 속도 (cm/s). 한 구간 시간 = 거리 / 속도, 최소 MinHopSeconds */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation", meta = (ClampMin = "100.0"))
	float TravelSpeed = 3000.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation", meta = (ClampMin = "0.01", Units = "s"))
	float MinHopSeconds = 0.12f;

	/** 허공의 별 높이: 이어진 적 중 가장 높은 머리 꼭대기에서 이만큼 위 (cm) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation", meta = (ClampMin = "0.0", Units = "cm"))
	float PhantomHeightAboveHead = 250.0f;

	/** 허공의 별 반경 = 무리 반경 + 이것, 최소 PhantomMinRadius (cm) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation", meta = (ClampMin = "0.0", Units = "cm"))
	float PhantomRadiusPadding = 150.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation", meta = (ClampMin = "0.0", Units = "cm"))
	float PhantomMinRadius = 200.0f;

	/** 허공의 별은 시전자 반대쪽으로 이 각도(도) 안에 고르게 놓인다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation", meta = (ClampMin = "0.0", ClampMax = "360.0"))
	float PhantomArcDegrees = 180.0f;

	/** 별자리가 완성되고 첫 타격 별이 떨어지기까지 (초) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation", meta = (ClampMin = "0.0", Units = "s"))
	float StrikeStartDelay = 0.2f;

	/** 허공의 별 사이 타격 간격 (초) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation", meta = (ClampMin = "0.01", Units = "s"))
	float StrikeInterval = 0.15f;

	/** 허공의 별에서 적 머리까지 떨어지는 시간 (초) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation", meta = (ClampMin = "0.01", Units = "s"))
	float StrikeFallSeconds = 0.2f;

	/** 마지막 타격 뒤 붕괴까지 (초) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation", meta = (ClampMin = "0.0", Units = "s"))
	float CollapseDelay = 0.1f;

	/** 타격(전이로 맞을 때·허공의 별 타격 묶음)마다 화면 흔들림 단계 (0~5) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation", meta = (ClampMin = "0", ClampMax = "5"))
	int32 HitShakeLevel = 1;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation")
	TSubclassOf<AWHCosmicCollapse> CollapseClass;

	/** 대상 ASC에 이 태그가 붙으면 죽은 것으로 보고 건너뛴다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation")
	FGameplayTag TargetDeadTag;

	/** 선: 시작점에서 정해진 속도·시간으로 날아가며 점과 선을 남긴다 (한 번 재생) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation|VFX")
	TObjectPtr<UNiagaraSystem> StreakVFX;

	/** 허공의 별 (StarLifetimeParameter 동안 떠 있음) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation|VFX")
	TObjectPtr<UNiagaraSystem> StarVFX;

	/** 적 머리에서 터지는 타격 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation|VFX")
	TObjectPtr<UNiagaraSystem> HitVFX;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation|VFX", meta = (ClampMin = "0.01"))
	float VFXScale = 1.0f;

	/** 전이·허공 자리 잇기 선의 점이 남아 있는 시간 (초). 별자리가 완성돼 타격이 끝날 때까지 보이게 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation|VFX", meta = (ClampMin = "0.0", Units = "s"))
	float LinkLineSeconds = 2.5f;

	/** 허공의 별이 내리꽂히는 선의 점이 남아 있는 시간 (초) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation|VFX", meta = (ClampMin = "0.0", Units = "s"))
	float StrikeLineSeconds = 0.4f;

	/** 허공의 별이 하나 떠오를 때마다 그 자리에서 나는 맑은 소리. 별마다 PhantomChimeSemitones만큼 음을 올린다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation|Sound")
	TObjectPtr<USoundBase> PhantomChimeSound;

	/** 허공의 별 순서별 음 높이 (반음, 12 = 한 옥타브 위). [0] = 첫 별. 모자라면 마지막 값 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation|Sound")
	TArray<float> PhantomChimeSemitones = { 0.f, 2.f, 4.f, 7.f, 9.f };

	/** 허공의 별이 내리꽂혀 적에게 닿을 때마다 한 번 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation|Sound")
	TObjectPtr<USoundBase> StrikeSound;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation|Sound")
	TObjectPtr<USoundAttenuation> SoundAttenuation;

	/** NS User 파라미터 이름 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation|VFX")
	FName StreakVelocityParameter = TEXT("Streak_Velocity");

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation|VFX")
	FName StreakSecondsParameter = TEXT("Streak_Seconds");

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation|VFX")
	FName LineSecondsParameter = TEXT("Lifetime_star");

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Constellation|VFX")
	FName StarLifetimeParameter = TEXT("Star_Lifetime");

private:
	/** 서버: 첫 적을 찾아 별을 날린다 */
	void StartConstellation();

	/** 서버: 지금 별 위치에서 To로 날아가는 구간. 도착하면 OnArrive */
	void FlyTo(const FVector& To, float LineSeconds, TFunction<void()> OnArrive);

	/** 서버: 적에 닿음 — 피해, 별가루, 다음 적으로 전이하거나 허공의 별로 */
	void ArriveAtEnemy(TWeakObjectPtr<AActor> Enemy);

	/** 서버: 남은 자리 수만큼 허공의 별 위치를 정하고 차례로 잇는다 */
	void StartPhantoms();
	void LinkNextPhantom();

	/** 서버: 허공의 별 Index가 적 전원에게 내리꽂힌다 / 그 타격이 닿음 */
	void StrikeFromPhantom(int32 Index);
	void ApplyStrike();

	void CollapseAll();

	/** 서버: 별자리에 별이 하나 이어짐 → 이어진 적 전원 별가루 +1 */
	void AddLinkMass();

	bool IsAlive(AActor* Enemy) const;
	static FVector GetHeadLocation(const AActor* Enemy);

	UFUNCTION(NetMulticast, Reliable)
	void Multicast_Streak(FVector_NetQuantize From, FVector_NetQuantize To, float Seconds, float LineSeconds);

	/** PhantomIndex = 몇 번째 허공의 별 (음 높이) */
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_Star(FVector_NetQuantize Location, float Lifetime, int32 PhantomIndex);

	/** bStrike = 허공의 별 타격 (StrikeSound) */
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_Hits(const TArray<FVector_NetQuantize>& Locations, bool bStrike);

	/** 별자리에 이어진 적 (순서대로) */
	TArray<TWeakObjectPtr<AActor>> LinkedEnemies;

	/** 날아가는 별의 지금 위치 (서버) */
	FVector StarLocation = FVector::ZeroVector;

	TArray<FVector> PhantomLocations;
	int32 PhantomsLinked = 0;
	int32 StrikesDone = 0;
};
