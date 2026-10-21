#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "WHCosmicSatellite.generated.h"

class AWHCosmicCollapse;
class UGameplayEffect;
class UNiagaraComponent;
class UNiagaraSystem;

/**
 * AWHCosmicSatellite
 * Cosmic Skill1 T2+: a small star orbiting the caster. When an enemy comes within SeekRadius it
 * leaves the orbit, flies into that enemy (damage + mass) and is gone.
 * The orbit is computed locally on every machine from the replicated start phase; the server
 * picks the target and tells everyone (Multicast_Seek), so no movement replication is needed.
 */
UCLASS()
class PROJECTWH_API AWHCosmicSatellite : public AActor
{
	GENERATED_BODY()

public:
	AWHCosmicSatellite();

	/** Server, before FinishSpawning. */
	void Init(float InPhaseDegrees, int32 InMassPerHit, TSubclassOf<AWHCosmicCollapse> InCollapseClass,
		TSubclassOf<UGameplayEffect> InDamageEffectClass, const FGameplayTagContainer& InSourceAbilityTags);

	bool IsSeeking() const { return SeekTarget != nullptr; }

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;

	UFUNCTION(NetMulticast, Reliable)
	void Multicast_Seek(AActor* Target);

	UFUNCTION(NetMulticast, Reliable)
	void Multicast_Impact(FVector Location);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Cosmic")
	TObjectPtr<UNiagaraComponent> VFXComponent;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	TObjectPtr<UNiagaraSystem> ImpactVFX;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic", meta = (ClampMin = "0.01"))
	float ImpactVFXScale = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float OrbitRadius = 140.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float OrbitHeight = 60.0f;

	/** Degrees per second */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float OrbitSpeed = 180.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float SeekRadius = 600.0f;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float SeekSpeed = 1800.0f;

	/** 타격 표(DT_WHDamage) 줄 */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Damage")
	FName DamageId;

	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float Lifetime = 15.0f;

	/** Once it starts seeking, it's gone after this long even if the target dies on the way. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Cosmic")
	float SeekTimeout = 2.0f;

private:
	UPROPERTY(Replicated)
	float PhaseDegrees = 0.0f;

	UPROPERTY()
	TObjectPtr<AActor> SeekTarget;

	float Age = 0.0f;
	int32 MassPerHit = 1;
	TSubclassOf<AWHCosmicCollapse> CollapseClass;
	TSubclassOf<UGameplayEffect> DamageEffectClass;
	FGameplayTagContainer SourceAbilityTags;
};
