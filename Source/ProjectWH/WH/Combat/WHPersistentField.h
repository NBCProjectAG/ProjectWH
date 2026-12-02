#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "WHPersistentField.generated.h"

class USphereComponent;
class UNiagaraComponent;
class UGameplayEffect;
class UAudioComponent;
class USoundAttenuation;
class USoundBase;

/**
 * AWHPersistentField
 * Stationary AoE zone spawned by AWHProjectile on impact (e.g. Skill2's persistent-tree fire field).
 * Repeatedly damages non-friendly targets standing inside it until it expires.
 */
UCLASS()
class PROJECTWH_API AWHPersistentField : public AActor
{
	GENERATED_BODY()

public:
	AWHPersistentField();

	void SetDamageEffectClass(TSubclassOf<UGameplayEffect> InDamageEffectClass) { DamageEffectClass = InDamageEffectClass; }
	void SetSourceAbilityTags(const FGameplayTagContainer& InTags) { SourceAbilityTags = InTags; }

	/** Must be called before BeginPlay (spawn deferred) */
	void SetActivationDelay(float InDelay) { ActivationDelay = FMath::Max(0.0f, InDelay); }

	/** Hit radius a spawned field will have. Call on the class default (BeginPlay already folds FieldScale into the sphere). */
	float GetDefaultFieldRadius() const;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;

	bool IsFriendlyTarget(const AActor* TargetActor) const;

	void TickDamage();

	/** Server: every damage tick, before the targets inside are damaged (even when nobody is inside). */
	virtual void OnServerDamageTick() {}

	/** Server: called for each hostile target inside the field on every damage tick, after its damage. */
	virtual void OnServerTickTarget(AActor* Target) {}

	/** Every machine: the field stopped damaging (its VFX is about to fade out). */
	virtual void OnFieldEnded() {}

	/** Windup over: swaps the windup VFX for the main VFX and starts damaging */
	void ActivateField();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Field")
	TObjectPtr<USphereComponent> CollisionComponent;

	// No Niagara System assigned here — each subclass BP picks its own asset in Class Defaults.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Field")
	TObjectPtr<UNiagaraComponent> VFXComponent;

	/** Shown only during ActivationDelay (e.g. a magic circle being drawn). Asset picked per subclass BP, same as VFXComponent. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Field")
	TObjectPtr<UNiagaraComponent> WindupVFXComponent;

	/**
	 * Seconds between spawning and the field going live (main VFX + damage). 0 = live on spawn, first
	 * damage after TickInterval. Above 0, the first damage lands the moment the windup ends.
	 */
	UPROPERTY(EditDefaultsOnly, Replicated, Category = "WH|Field", meta = (ClampMin = "0.0"))
	float ActivationDelay = 0.0f;

	/** false: the field never damages on its own (a subclass deals the damage some other way). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Field")
	bool bDamageOnTick = true;

	/** How often (seconds) the field damages everyone currently inside it. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Field", meta = (EditCondition = "bDamageOnTick"))
	float TickInterval = 1.0f;

	/** How long the field stays active (after ActivationDelay) before disappearing. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Field")
	float FieldDuration = 5.0f;

	/** Grows the hit sphere and both VFX together (1 = as authored in the BP). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Field", meta = (ClampMin = "0.1"))
	float FieldScale = 1.0f;

	/** Extra lifetime after the field ends, long enough for the main VFX's dissolve (NS_FireStorm ~1 s). */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Field", meta = (ClampMin = "0.0", Units = "s"))
	float VFXFadeOutTime = 1.2f;

	/** 장판이 나타난 순간부터 붙어서 나는 소리. 장판이 끝나면 VFXFadeOutTime 동안 줄어들며 꺼진다 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Field|Sound")
	TObjectPtr<USoundBase> FieldSound;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Field|Sound")
	TObjectPtr<USoundAttenuation> FieldSoundAttenuation;

	/** 장판이 나타날 때(시전) 그 자리에서 한 번 나는 소리. 감쇠는 FieldSoundAttenuation */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Field|Sound")
	TObjectPtr<USoundBase> StartSound;

	/** 장판이 닫힐 때 나는 소리. 소리 안의 CloseSoundHitTime 순간이 장판 끝 + CloseSoundDelay에 오도록 미리 시작한다 (모자라면 앞부분을 건너뜀) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Field|Sound")
	TObjectPtr<USoundBase> CloseSound;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Field|Sound", meta = (ClampMin = "0.0", Units = "s"))
	float CloseSoundHitTime = 0.0f;

	/** 장판 끝에서 닫히는 순간까지 (VFX가 사라지며 닫히는 때) */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Field|Sound", meta = (Units = "s"))
	float CloseSoundDelay = 0.0f;

	TSubclassOf<UGameplayEffect> DamageEffectClass;
	FGameplayTagContainer SourceAbilityTags;

	/** 타격 표(DT_WHDamage) 줄. 장판 피해의 계수·성질. 비우면 예전 칸 계수 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Damage")
	FName DamageId;

private:
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> FieldAudioComponent;

	FTimerHandle TickTimerHandle;
	FTimerHandle ActivationTimerHandle;
};
