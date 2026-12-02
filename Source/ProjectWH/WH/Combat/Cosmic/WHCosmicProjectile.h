#pragma once

#include "CoreMinimal.h"
#include "WH/Combat/WHProjectile.h"
#include "WHCosmicProjectile.generated.h"

class AWHCosmicCollapse;
class AWHCosmicSatellite;
class UAudioComponent;
class USoundAttenuation;
class USoundBase;

/**
 * AWHCosmicProjectile
 * Cosmic Skill1 "Star Bolt". Every tier is a BP of this class with different options:
 * - T1: MassPerHit only
 * - T2: + SatelliteClass (each cast leaves an orbiting satellite, up to MaxSatellites)
 * - T3 Supernova: + ImpactRadius (hit splashes damage + mass around the target)
 * - T3 BlackHole: + bDragEnemies (slow, flies through enemies dragging them along, collapses where it ends)
 * (T3 Pulsar is AWHCosmicPulsarBolt.)
 * - 조합 a 초승달 파동: bPierceEnemies + BurstAfterSeconds (뚫고 지나가다 사거리 끝·벽에서 터짐)
 * The Cosmic basic attack bolt is also this class, with bCanTriggerCollapse off.
 */
UCLASS()
class PROJECTWH_API AWHCosmicProjectile : public AWHProjectile
{
	GENERATED_BODY()

public:
	AWHCosmicProjectile();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnServerHitTarget(AActor* Target, const FHitResult& Hit) override;
	virtual void OnServerImpact(const FHitResult& Hit, AActor* DirectTarget) override;

	void SpawnSatellite();

	UFUNCTION()
	void OnDragOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void TickDrag();

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	int32 MassPerHit = 1;

	/** false: hits only stack mass, never set off a collapse (basic attack). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	bool bCanTriggerCollapse = true;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	TSubclassOf<AWHCosmicCollapse> CollapseClass;

	/** > 0: other enemies within this radius of the hit get SplashMass (mass only, no damage). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (ClampMin = "0.0"))
	float SplashMassRadius = 0.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (EditCondition = "SplashMassRadius > 0"))
	int32 SplashMass = 1;

	/** > 0: the bolt bursts here — damage + mass on every enemy within this radius, also when it hits the floor or a wall. ExplosionLevel이 있으면 그걸 쓴다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float ImpactRadius = 0.0f;

	/** 폭발 범위 단계 1~10 (프로젝트 설정 WH Combat → Size Levels). 0 = ImpactRadius 그대로. 강화가 더한다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (ClampMin = "0", ClampMax = "10"))
	int32 ExplosionLevel = 0;

	float GetImpactRadius() const;

	/** Spawned around the caster on each cast (T2+). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	TSubclassOf<AWHCosmicSatellite> SatelliteClass;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	int32 MaxSatellites = 3;

	/** BlackHole: passes through enemies, drags each one it touches, collapses where it stops. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	bool bDragEnemies = false;

	/** BlackHole: cm/s the dragged enemies are pulled toward the bolt. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (EditCondition = "bDragEnemies"))
	float DragSpeed = 3000.0f;

	/** 관통: 적을 뚫고 지나가며 PierceRadius 안에 들어온 적마다 한 번 피해 + MassPerHit (멈추는 건 벽·바닥뿐) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	bool bPierceEnemies = false;

	/** 관통 판정 반경 (cm). 보이는 탄 폭에 맞춘다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (EditCondition = "bPierceEnemies", ClampMin = "1.0"))
	float PierceRadius = 150.0f;

	/** 서버: 관통·끌기 중 처음 닿은 적에게 피해 + 별가루 (한 번씩) */
	bool HitPassingEnemy(AActor* Enemy);
	void TickPierce();
	FTimerHandle PierceTimerHandle;
	FVector LastPierceLocation = FVector::ZeroVector;

	/** > 0: 이 시간(초)이 지나면 어디에도 안 닿았어도 그 자리에서 터진다 (사거리 끝) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (ClampMin = "0.0", Units = "s"))
	float BurstAfterSeconds = 0.0f;

	/** 터진 자리에 CollapseClass 붕괴를 만든다 (적이 없어도) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	bool bCollapseAtImpact = false;

	/** 서버: 지금 자리에서 터진다 (BurstAfterSeconds) */
	void Burst();

	// --- 포물선 투척 (a 후보 성단탄). BP에서 Replicate Movement를 켜야 클라이언트가 같은 궤도로 본다

	/** 쏜 방향 LobDistance 앞 바닥(락온 중이면 대상)에 떨어지도록 포물선으로 던진다. 중력은 ProjectileMovement 중력 배율 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Lob")
	bool bLobToTarget = false;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Lob", meta = (EditCondition = "bLobToTarget", ClampMin = "100.0"))
	float LobDistance = 1000.0f;

	/** 0 = 낮고 빠르게, 1 = 높고 느리게 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Lob", meta = (EditCondition = "bLobToTarget", ClampMin = "0.05", ClampMax = "0.95"))
	float LobArc = 0.5f;

	/**
	 * 날아가는 동안 탄에 붙어 나는 소리 (LaunchSound 대신). 던지는 순간 시작하고, 길이가 바닥에 닿기까지 걸리는 시간과 같아지도록
	 * 재생 속도를 바꾼다. 무언가에 닿으면 바로 멈추고 그때부터 ImpactSound가 이어진다
	 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Lob|Sound", meta = (EditCondition = "bLobToTarget"))
	TObjectPtr<USoundBase> LobSound;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Lob|Sound", meta = (EditCondition = "bLobToTarget"))
	TObjectPtr<USoundAttenuation> LobSoundAttenuation;

	/** 길이를 맞출 때 재생 속도 한계 (너무 늘이거나 줄이면 소리가 뭉개진다). 넘으면 이 값에서 멈춘다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Lob|Sound", meta = (EditCondition = "bLobToTarget", ClampMin = "0.1"))
	float LobSoundMinPitch = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Lob|Sound", meta = (EditCondition = "bLobToTarget", ClampMin = "0.1"))
	float LobSoundMaxPitch = 2.0f;

	/** 닿았을 때 LobSound를 끄는 시간 (뚝 끊기는 잡음 없이) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Lob|Sound", meta = (EditCondition = "bLobToTarget", ClampMin = "0.0", Units = "s"))
	float LobSoundStopFadeSeconds = 0.05f;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> LobAudioComponent;

	virtual void OnImpactCosmetic(const FHitResult& HitResult) override;

	/** 서버가 정한, 던져서 바닥(락온 대상)에 닿기까지 걸리는 시간. 스폰과 함께 보내 모든 머신이 같은 때 소리를 낸다 */
	UPROPERTY(Replicated)
	float LobFlightTime = 0.0f;

	void LaunchLob();

	/** LobSound를 LobFlightTime 길이로 맞춰 탄에 붙여 재생한다 */
	void PlayLobSound();

	// --- 갈라지기 (a 후보 성단탄): 터진 자리에서 작은 탄들이 주변 적에게 하나씩 날아간다

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Split")
	TSubclassOf<AWHCosmicProjectile> SplitProjectileClass;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Split", meta = (ClampMin = "0"))
	int32 SplitCount = 0;

	/** 이 반경 안의 적을 가까운 순서로 하나씩 겨눈다. 적이 모자라면 남은 탄은 고르게 퍼진다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Split", meta = (ClampMin = "0.0"))
	float SplitSeekRadius = 900.0f;

	/** > 0: 갈라진 탄이 먼저 분수처럼 위로 튀어 오르고(중력을 받아 꼭대기에서 느려짐) 이 시간 뒤 각자 적에게 내리꽂힌다. 갈라진 탄 BP는 Replicate Movement를 켜야 한다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Split", meta = (ClampMin = "0.0", Units = "s"))
	float SplitRiseSeconds = 0.0f;

	/** 튀어 오를 때 속도 (cm/s)와 올려 쏘는 각도 (도) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Split", meta = (EditCondition = "SplitRiseSeconds > 0", ClampMin = "0.0"))
	float SplitRiseSpeed = 700.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Split", meta = (EditCondition = "SplitRiseSeconds > 0", ClampMin = "0.0", ClampMax = "90.0"))
	float SplitRisePitch = 65.0f;

	/** 몇 번 갈라지나 (1 = 이 탄만 갈라지고 갈라진 탄은 안 갈라짐). 강화(SplitGenerationsDelta)가 더한다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Split", meta = (ClampMin = "1"))
	int32 SplitGenerations = 1;

	/** 갈라진 탄이 다시 갈라질 때 몇 개로 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Split", meta = (ClampMin = "1"))
	int32 SubSplitCount = 2;

	/** 서버: 남은 갈라지기 횟수. -1 = 아직 안 정함 (맨 처음 탄은 BeginPlay에서, 갈라진 탄은 부모가 정한다) */
	int32 RemainingSplits = -1;

	/** Exclude(방금 맞은 적)는 겨누지 않는다 */
	void SpawnSplitProjectiles(const FVector& Origin, const AActor* Exclude);

	/** 서버: 갈라진 탄이 오르기를 끝내고 Target(없으면 FallbackDirection)으로 날아간다 */
	void StartSeek(TWeakObjectPtr<AActor> Target, FVector FallbackDirection);

	// --- 튕기기 (a 후보 도약하는 별). bPierceEnemies와 함께 쓴다 (벽에만 부딪히고 적은 판정으로 맞힌다)

	/** > 0: 적을 맞힐 때마다 가까운 다음 적으로 방향을 꺾는다 (최대 이 횟수). 다음 적이 없거나 다 튕기면 끝난다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Bounce", meta = (ClampMin = "0"))
	int32 BounceCount = 0;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Bounce", meta = (ClampMin = "0.0"))
	float BounceSeekRadius = 900.0f;

	/** 다음 적을 따라가는 힘 (cm/s²) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Bounce", meta = (ClampMin = "0.0"))
	float BounceHomingAcceleration = 30000.0f;

	/** 마지막으로 맞은 적은 별가루와 상관없이 붕괴 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Bounce")
	bool bCollapseLastBounce = true;

	/** 서버: 이번에 맞은 적에서 다음 적으로 꺾거나, 끝낸다 */
	void Bounce(AActor* HitEnemy);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_BounceHit(FVector Location);

	int32 BouncesDone = 0;

	TArray<TWeakObjectPtr<AActor>> DraggedActors;
	FTimerHandle DragTimerHandle;
};
