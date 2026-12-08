#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "WHCosmicCollapse.generated.h"

class UAudioComponent;
class UGameplayEffect;
class UNiagaraComponent;
class UNiagaraSystem;
class USoundAttenuation;
class USoundBase;

/**
 * AWHCosmicCollapse
 * Spawned where an enemy's Cosmic mass hit the threshold. Hits that enemy once, then for Duration
 * drags nearby enemies toward its center and gives each one +1 mass the first time it touches
 * them — which can collapse them too (the chain reaction).
 * Resonance: Supernova x2 → explodes when it ends; BlackHole x2 → merges into a nearby collapse.
 */
UCLASS()
class PROJECTWH_API AWHCosmicCollapse : public AActor
{
	GENERATED_BODY()

public:
	AWHCosmicCollapse();

	/** Server, before FinishSpawning. */
	void Init(AActor* InCollapsedTarget, TSubclassOf<UGameplayEffect> InDamageEffectClass, const FGameplayTagContainer& InSourceAbilityTags, float InDamageScale = 1.f);

protected:
	virtual void BeginPlay() override;

	void TickPull();
	void EndCollapse();

	/** BlackHole resonance: another collapse absorbed this one — last longer and grow. */
	void Absorb();

	UFUNCTION(NetMulticast, Reliable)
	void Multicast_SetVFXScale(float Scale);

	UFUNCTION(NetMulticast, Reliable)
	void Multicast_Explode(float Scale);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Cosmic")
	TObjectPtr<UNiagaraComponent> VFXComponent;

	/** Supernova resonance explosion, spawned once when the collapse ends. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	TObjectPtr<UNiagaraSystem> ExplosionVFX;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float Duration = 1.5f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float PullRadius = 350.0f;

	/** cm/s toward the center */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float PullSpeed = 600.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float ExplosionRadius = 450.0f;

	/** 폭발 범위 단계 1~10 (프로젝트 설정 WH Combat → Size Levels). 0 = ExplosionRadius 그대로 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (ClampMin = "0", ClampMax = "10"))
	int32 ExplosionLevel = 0;

	/** BlackHole resonance: collapses closer than this merge into one. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float MergeRadius = 500.0f;

	/** BlackHole resonance: each merged collapse grows pull/explosion radius (and VFX) by this much (1 = +100%). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float AbsorbScaleGain = 0.35f;

	/** Mass given once to each enemy the gravity point first touches. It never triggers a collapse by itself (no chain). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	int32 ChainMassPerTouch = 1;

	/** Kept alive this long after the collapse ends so its VFX can fade out. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float VFXLingerSeconds = 1.5f;

	/** > 0: every this many seconds (first one right away) the gravity point pulses — yanks and damages everything in range. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Pulse", meta = (ClampMin = "0.0"))
	float PulseInterval = 0.0f;

	/** cm/s toward the center while a pulse's yank lasts. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Pulse", meta = (EditCondition = "PulseInterval > 0"))
	float PulsePullSpeed = 1500.0f;

	/** How long each pulse's yank lasts. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Pulse", meta = (EditCondition = "PulseInterval > 0"))
	float PulsePullSeconds = 0.2f;

	/**
	 * Damage applied on every pulse. Applied without the skill's source tags, so the skill's tier
	 * coefficient doesn't multiply it (otherwise 6 pulses × T3 coefficient would dwarf the hit itself).
	 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Pulse", meta = (EditCondition = "PulseInterval > 0"))
	TSubclassOf<UGameplayEffect> PulseDamageEffectClass;

	/** 타격 표(DT_WHDamage) 줄: 맥동 피해 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Pulse", meta = (EditCondition = "PulseInterval > 0"))
	FName PulseDamageId;

	/** 타격 표 줄: 붕괴한 적 자신이 받는 한 방 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Damage")
	FName DamageId;

	/** 타격 표 줄: 끝날 때 폭발 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Damage")
	FName BurstDamageId;

	/** Spawned at the center on every pulse (clients). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Pulse", meta = (EditCondition = "PulseInterval > 0"))
	TObjectPtr<UNiagaraSystem> PulseVFX;

	/** 맥동마다 화면 흔들림 단계 (1~5, 프로젝트 설정 WH Combat). 0 = 안 흔듦 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Pulse", meta = (EditCondition = "PulseInterval > 0", ClampMin = "0", ClampMax = "5"))
	int32 PulseShakeLevel = 0;

	/** 붕괴가 생기는 순간 화면 흔들림 단계 (1~5). 0 = 안 흔듦 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (ClampMin = "0", ClampMax = "5"))
	int32 StartShakeLevel = 0;

	/** 붕괴가 생기는 순간 그 자리에서 한 번 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Sound")
	TObjectPtr<USoundBase> CollapseSound;

	/** 끌어당기는 동안 붙어서 나는 소리. 끌어당김이 끝나면 PullSoundFadeOutSeconds 동안 줄어들며 꺼진다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Sound")
	TObjectPtr<USoundBase> PullSound;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Sound", meta = (ClampMin = "0.0", Units = "s"))
	float PullSoundFadeOutSeconds = 0.3f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic|Sound")
	TObjectPtr<USoundAttenuation> SoundAttenuation;

	void TickPulse();

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_Pulse();

private:
	UPROPERTY()
	TObjectPtr<AActor> CollapsedTarget;

	TSubclassOf<UGameplayEffect> DamageEffectClass;
	FGameplayTagContainer SourceAbilityTags;
	float DamageScale = 1.0f;

	TSet<TWeakObjectPtr<AActor>> TouchedActors;
	float RadiusScale = 1.0f;
	bool bEnded = false;

	/** World time until which the last pulse keeps yanking. */
	double PulsePullEndTime = 0.0;

	FTimerHandle PullTimerHandle;
	FTimerHandle PulseTimerHandle;
	FTimerHandle EndTimerHandle;

	/** 클라: 끌어당김이 끝나는 시각(Duration, 흡수되면 다시)에 PullAudio를 줄여 끈다 */
	void SchedulePullSoundFade();

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> PullAudio;

	FTimerHandle PullSoundFadeTimerHandle;
};
