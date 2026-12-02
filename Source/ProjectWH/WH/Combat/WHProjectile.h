#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "WH/AbilitySystem/Component/WHAugmentTypes.h"
#include "WHProjectile.generated.h"

class USphereComponent;
class UProjectileMovementComponent;
class UGameplayEffect;
class UNiagaraComponent;
class UNiagaraSystem;
class USoundAttenuation;
class USoundBase;
class AWHPersistentField;

/**
 * AWHProjectile
 * Base projectile actor for ranged magic attacks (e.g. Energy Bolt):
 * - Replicated actor with ProjectileMovementComponent
 * - Evaluates parry counter on hit (State.Monster.Telegraph.Parryable)
 * - Applies damage Gameplay Effect (Combat.Damage.Magic)
 */
UCLASS()
class PROJECTWH_API AWHProjectile : public AActor
{
	GENERATED_BODY()

public:
	AWHProjectile();

	USphereComponent* GetCollisionComponent() const { return CollisionComponent; }
	UProjectileMovementComponent* GetProjectileMovement() const { return ProjectileMovementComponent; }

	void SetDamageEffectClass(TSubclassOf<UGameplayEffect> InClass) { DamageEffectClass = InClass; }
	void SetStaggerEffectClass(TSubclassOf<UGameplayEffect> InClass) { StaggerEffectClass = InClass; }

	/**
	 * Tags identifying the ability that spawned this projectile (e.g. Ability.Skill1). Stamped onto
	 * the damage GE spec's Source Tags on hit so a shared damage GE's Execution Calculation
	 * (WHBasicDamageExecution) can tell which skill dealt the hit and apply the right coefficient.
	 * The projectile is spawned directly via the ASC (not UGameplayAbility::MakeOutgoingGameplayEffectSpec),
	 * so AbilityTags wouldn't otherwise reach the spec's Source Tags at all.
	 */
	void SetSourceAbilityTags(const FGameplayTagContainer& InTags) { SourceAbilityTags = InTags; }

	/** 서버, 스폰 확정 전: 한 번에 여러 발 쏠 때 첫 발만 발사 소리를 내게 나머지를 끈다 */
	void SetLaunchSoundMuted(bool bMuted) { bLaunchSoundMuted = bMuted; }

	/** Returns true if the target is an ally (shares identical TeamTag with instigator) */
	UFUNCTION(BlueprintCallable, Category = "WH|Combat")
	bool IsFriendlyTarget(const AActor* TargetActor) const;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Projectile")
	TObjectPtr<USphereComponent> CollisionComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Projectile")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovementComponent;

	/**
	 * Every projectile variant's looping travel VFX (e.g. a fireball's flame trail). Exists on the
	 * base class so every subclass gets this slot automatically instead of each BP having to add
	 * its own visual component by hand. Assign the Niagara System per-BP in Class Defaults.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Projectile")
	TObjectPtr<UNiagaraComponent> VFXComponent;

	/** 피격 지점에 한 번 띄우는 VFX. +X가 투사체 진행 방향을 향하도록 회전해서 스폰한다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Projectile")
	TObjectPtr<UNiagaraSystem> ImpactVFX;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Projectile", meta = (ClampMin = "0.01"))
	float ImpactVFXScale = 1.0f;

	/** 터질 때 화면 흔들림 단계 (1~5, 프로젝트 설정 WH Combat). 0 = 안 흔듦 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Projectile", meta = (ClampMin = "0", ClampMax = "5"))
	int32 ImpactShakeLevel = 0;

	/** 피격 지점에 ImpactVFX와 함께 똑바로 세워 띄우는 VFX (예: 바닥에서 솟는 수정) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Projectile")
	TObjectPtr<UNiagaraSystem> SecondaryImpactVFX;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Projectile", meta = (ClampMin = "0.01"))
	float SecondaryImpactVFXScale = 1.0f;

	/** > 0: 터진 뒤 바로 없애지 않고 그 자리에 멈춰 이 시간(초) 동안 VFX를 꺼 가며 남긴다 (꼬리가 툭 끊기지 않고 사라지게) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Projectile", meta = (ClampMin = "0.0", Units = "s"))
	float ImpactLingerSeconds = 0.0f;

	/** 나타날 때(발사) 그 자리에서 한 번 나는 소리 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Projectile|Sound")
	TObjectPtr<USoundBase> LaunchSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Projectile|Sound")
	TObjectPtr<USoundAttenuation> LaunchSoundAttenuation;

	/** 터질 때(맞은 자리) 한 번 나는 소리 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Projectile|Sound")
	TObjectPtr<USoundBase> ImpactSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Projectile|Sound")
	TObjectPtr<USoundAttenuation> ImpactSoundAttenuation;

	/** 서버가 스폰과 함께 보낸다 */
	UPROPERTY(Replicated)
	bool bLaunchSoundMuted = false;

	/** 서버: 터진 뒤 정리 — ImpactLingerSeconds가 있으면 멈춰서 남기고, 없으면 바로 없앤다 */
	void FinishImpact();

	// --- 크기 단계 (프로젝트 설정 WH Combat → Size Levels). 0 = 단계를 안 쓰고 BP에 적힌 크기 그대로

	/** 1~10. 강화 증강(ProjectileModifiers)이 생길 때 더한다. 스폰과 함께 복제되어 모든 머신이 같은 크기로 그린다 */
	UPROPERTY(EditDefaultsOnly, Replicated, BlueprintReadOnly, Category = "WH|Projectile|Size", meta = (ClampMin = "0", ClampMax = "10"))
	int32 SizeLevel = 0;

	/** BP에 놓인 VFX(그 크기 그대로)가 보이는 지름 (cm). 단계 지름 ÷ 이 값만큼 VFX를 키우거나 줄인다. 0 = VFX는 그대로 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Projectile|Size", meta = (ClampMin = "0.0", Units = "cm"))
	float VFXNativeDiameter = 0.0f;

	/** 맞는 크기(충돌 구)도 단계 지름에 맞춘다. 낮게 날며 커지면 바닥에 닿는 탄·관통 탄은 끈다 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Projectile|Size")
	bool bSizeDrivesCollision = true;

	/** 서버: 생길 때 시전자의 강화 증강 합 (서브클래스가 갈라지기 등에 쓴다) */
	FWHProjectileModifierStruct AppliedModifier;

	/** 지금 단계의 지름 (cm). 단계를 안 쓰면 0 */
	float GetSizeDiameter() const;

	/** 모든 머신: SizeLevel에 맞춰 VFX·충돌 크기를 정한다 */
	void ApplySizeLevel();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** BP에 놓인 VFX 크기 (단계로 다시 맞출 때의 기준) */
	FVector AuthoredVFXScale = FVector::OneVector;

	/**
	 * Gameplay Effect applying magic damage to hit target. Not EditDefaultsOnly on purpose: every
	 * spawner (WHAbility_ProjectileSkill, WHAbility_BasicAttack) always calls SetDamageEffectClass
	 * right after spawning, so a per-BP default here would be dead data that only invites mistakes
	 * (e.g. wiring an augment tree's self-buff GE here instead of the actual on-hit damage GE).
	 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Damage")
	TSubclassOf<UGameplayEffect> DamageEffectClass;

	/** 타격 표(DT_WHDamage) 줄. 이 투사체가 주는 피해의 계수·성질. 비우면 예전 칸 계수 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Damage")
	FName DamageId;

	/** Gameplay Effect applying stagger/groggy upon successful parry */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Parry")
	TSubclassOf<UGameplayEffect> StaggerEffectClass;

	/**
	 * If set, impact spawns this persistent AoE field (which handles its own repeated damage) instead
	 * of applying DamageEffectClass directly to the hit target. Used by persistent-tree skills (e.g.
	 * Skill2's fire field) whose projectile is just delivery — the field is what actually deals damage.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Damage")
	TSubclassOf<AWHPersistentField> FieldClassToSpawnOnImpact;

	/** Tag identifying an enemy attack that is parryable */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Parry")
	FGameplayTag ParryTelegraphTag;

	UPROPERTY()
	bool bHasImpacted = false;

	UPROPERTY()
	FGameplayTagContainer SourceAbilityTags;

	UFUNCTION()
	virtual void OnHit(
		UPrimitiveComponent* HitComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		FVector NormalImpulse,
		const FHitResult& Hit);

	/** Server: a hostile target was just hit (after damage/field spawn). Subclasses add on-hit effects here. */
	virtual void OnServerHitTarget(AActor* Target, const FHitResult& Hit) {}

	/** Server: the projectile is about to burst at Hit, whatever it hit (enemy, wall, floor). DirectTarget = the enemy it hit, or null. */
	virtual void OnServerImpact(const FHitResult& Hit, AActor* DirectTarget) {}

	/** Spawns FieldClassToSpawnOnImpact at the impact point, handing it the same damage GE/source tags. */
	void SpawnPersistentField(const FHitResult& Hit);

	/** Multicast RPC to broadcast impact VFX/SFX to all clients */
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_OnImpact(const FHitResult& HitResult);

	/** 터질 때 각 머신(데디 서버 제외)의 연출 — 하위 클래스가 덧붙인다 */
	virtual void OnImpactCosmetic(const FHitResult& HitResult) {}

	/** Blueprint hook for spawning impact VFX / SFX */
	UFUNCTION(BlueprintImplementableEvent, Category = "WH|Projectile")
	void OnProjectileImpact(const FHitResult& HitResult);
};
