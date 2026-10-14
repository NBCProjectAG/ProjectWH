#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Actor.h"
#include "WHRoomTrapBase.generated.h"

class UAbilitySystemComponent;
class UBoxComponent;
class UGameplayEffect;
class UWHRoomComponent;

UENUM(BlueprintType)
enum class EWHTrapTargetPolicy : uint8
{
	PlayersOnly UMETA(DisplayName = "Players Only"),
	MonstersOnly UMETA(DisplayName = "Monsters Only"),
	All UMETA(DisplayName = "Players And Monsters")
};

UENUM(BlueprintType)
enum class EWHTrapPhase : uint8
{
	Inactive,
	Warning,
	Active,
	Cooldown
};

/** Common room-owned environmental trap. Subclasses implement the damage schedule or movement. */
UCLASS(Abstract, Blueprintable)
class PROJECTWH_API AWHRoomTrapBase : public AActor, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AWHRoomTrapBase();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server: binds traps placed as Child Actors or spawned by a TrapSet to their room. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Trap")
	void BindToRoom(UWHRoomComponent* Room);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Trap")
	void StartTrap();

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Trap")
	void StopTrap();

	UFUNCTION(BlueprintPure, Category = "WH|Trap")
	EWHTrapPhase GetTrapPhase() const { return TrapPhase; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void StartBehavior() PURE_VIRTUAL(AWHRoomTrapBase::StartBehavior, );
	virtual void StopBehavior() {}

	void SetTrapPhase(EWHTrapPhase NewPhase);
	/** For future moving or contact traps: apply the configured GE to one overlapping target. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Trap")
	bool ApplyTrapEffect(AActor* Target);
	bool IsTargetEligible(const AActor* Target) const;
	void ApplyToOverlappingTargets();

	/** Runs on server and clients when the replicated phase changes; drive warning and active VFX here. */
	UFUNCTION(BlueprintImplementableEvent, Category = "WH|Trap")
	void ReceiveTrapPhaseChanged(EWHTrapPhase NewPhase);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Trap")
	TObjectPtr<UBoxComponent> EffectBounds;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Activation")
	bool bStartOnRoomStart = true;

	/** 0 disables selection activation. Match the choice/spawner number; turn off Start On Room Start to wait for the choice. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Activation", meta = (ClampMin = "0"))
	int32 SpawnerGroupNumber = 0;

	/** Only for independently placed actors. Child Actors and TrapSet actors bind automatically. */
	UPROPERTY(EditInstanceOnly, Category = "WH|Trap|Activation")
	TObjectPtr<AActor> RoomActorOverride;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Target")
	EWHTrapTargetPolicy TargetPolicy = EWHTrapTargetPolicy::PlayersOnly;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Effect", meta = (ClampMin = "0.0"))
	float DamageAmount = 10.f;

	/** Defaults to the native instant trap damage GE. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Effect")
	TSubclassOf<UGameplayEffect> DamageEffectClass;

	/** Optional. The GE defines the status effect; Data.Trap.DebuffDuration/Magnitude are passed as SetByCaller values. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Effect")
	TSubclassOf<UGameplayEffect> DebuffEffectClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Effect", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DebuffChance = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Effect", meta = (ClampMin = "0.0"))
	float DebuffDuration = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Trap|Effect")
	float DebuffMagnitude = 1.f;

	UFUNCTION()
	void OnRep_TrapPhase();

	UPROPERTY(ReplicatedUsing = OnRep_TrapPhase, BlueprintReadOnly, Category = "WH|Trap")
	EWHTrapPhase TrapPhase = EWHTrapPhase::Inactive;

private:
	void HandleRoomStateChanged(UWHRoomComponent* Room);
	void HandleSpawnerGroupSelected(UWHRoomComponent* Room, int32 SelectedNumber);

	UPROPERTY(VisibleAnywhere, Category = "WH|Trap")
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	TWeakObjectPtr<UWHRoomComponent> RoomComponent;
	bool bRunning = false;
};
