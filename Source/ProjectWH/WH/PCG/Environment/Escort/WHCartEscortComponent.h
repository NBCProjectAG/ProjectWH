#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "WH/Interaction/WHCartInteractableComponent.h"
#include "WHCartEscortComponent.generated.h"

class AWHTreasureChest;
class UWHRoomComponent;
class UWHRoomMonsterSpawnerComponent;
class USphereComponent;
class USplineComponent;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;
class UNiagaraSystem;
class UNiagaraComponent;

UENUM(BlueprintType)
enum class EWHCartEscortState : uint8 { Waiting, Escorting, Arrived, Destroyed };

/** A world marker near the route and the name of a spawner component on the owning room. */
USTRUCT(BlueprintType)
struct FWHCartWaveTrigger
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<AActor> Marker = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName SpawnerComponentName = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1.0", Units="cm")) float TriggerRadius = 600.f;
};

/** Add to an existing cart BP. The cart BP owns its mesh; this component owns escort gameplay. */
UCLASS(ClassGroup=(WH), meta=(BlueprintSpawnableComponent, DisplayName="WH Cart Escort"))
class PROJECTWH_API UWHCartEscortComponent : public UWHCartInteractableComponent
{
	GENERATED_BODY()
public:
	UWHCartEscortComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual bool CanInteract(const APawn* Instigator) const override;
	virtual void Interact(APawn* Instigator) override;
	virtual void EndHoldInteract(APawn* Instigator) override;
	virtual float GetHoldReleaseDistance(float) const override { return HoldReleaseDistance; }
	/** Server: only the pawn that began pushing may release the hold. */
	void StopPush(APawn* Instigator);
	/** 0..1 share of the route travelled (for the objective panel). */
	float GetRouteProgress() const;
	/** Client: true while the cart transform comes from the replicated route distance instead of stepped ReplicatedMovement. */
	bool IsClientRouteSmoothingActive() const;

	/** Optional explicit route. A child cart automatically uses its parent room's Route spline. */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Escort|Route") TObjectPtr<AActor> RouteActor;
	/** Assign the dungeon room actor when the cart is a separately placed actor. Child actors find their parent room automatically. */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Escort|Room") TObjectPtr<AActor> RoomActorOverride;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Route", meta=(ClampMin="1.0", Units="cm/s")) float MoveSpeed = 100.f;
	/** Raises the entire cart above the authored route without moving the route points or destination circle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Route", meta=(Units="cm")) float CartHeightOffset = 0.f;
	/** Release F hold and stop the cart beyond this distance from the cart's collision surface. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Route", meta=(ClampMin="1.0", Units="cm")) float HoldReleaseDistance = 650.f;
	/** Wagon02's tongue faces local -Y; +90 degrees aligns it with the spline tangent. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Route", meta=(Units="deg")) float FacingYawOffset = 90.f;
	/** Client: how quickly the locally predicted route distance is pulled toward the server value (per second). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Route|Network", meta=(ClampMin="0.1")) float ClientCorrectionRate = 3.f;
	/** Client: snap to the server route distance when the local prediction is off by more than this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Route|Network", meta=(ClampMin="1.0", Units="cm")) float ClientSnapDistance = 200.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Health", meta=(ClampMin="0.0", Units="cm")) float HeightTolerance = 300.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Health", meta=(ClampMin="1.0")) float MaxHealth = 500.f;
	/** Nearby room monsters damage the cart while they remain in this radius. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Health", meta=(ClampMin="1.0", Units="cm")) float MonsterDamageRadius = 180.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Health", meta=(ClampMin="0.0")) float DamagePerMonsterPerSecond = 10.f;
	/** A living monster within this horizontal distance from the cart prevents and interrupts pushing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Interaction", meta=(ClampMin="0.0", Units="cm")) float MonsterPushBlockRadius = 500.f;
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Escort|Waves") TArray<FWHCartWaveTrigger> WaveTriggers;
	/** Keep room spawners dormant until escort wave triggers or the optional ambient start activate them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Waves") bool bDisableRoomStartSpawns = true;
	/** Keep the escort room active until the cart arrives or the failure waves are defeated. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Room") bool bUseManualRoomClear = true;
	/** If no explicit Wave Triggers are set, pair room spawners with intermediate CartPathPoint_ markers in name order. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Waves") bool bAutoWaveAtWaypoints = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Waves", meta=(ClampMin="1.0", Units="cm")) float AutoWaveTriggerRadius = 600.f;
	/** Optional small repeating spawner on the room. Configure its repeat interval and living cap there. */
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Escort|Waves") FName AmbientSpawnerComponentName = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Reward") TSubclassOf<AWHTreasureChest> RewardChestClass;
	/** Defaults to DT_WHTreasureChest / Test_TreasureChest; overrides the old BP chest item IDs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Reward", meta=(RowType="WHLootTableRowStruct")) FDataTableRowHandle RewardLootProfile;
	/** The reward stays visible on the cart and becomes interactable only at arrival. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Reward") bool bShowLockedChestOnCart = true;
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Escort|Reward") TObjectPtr<AActor> RewardSpawnMarker;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Destination") TObjectPtr<UStaticMesh> DestinationCircleMesh;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Destination") TObjectPtr<UMaterialInterface> DestinationCircleMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Destination", meta=(ClampMin="0.1")) float DestinationCircleScale = 2.f;
	/** Preferred animated destination circle. Leave empty to use only the optional static mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Destination") TObjectPtr<UNiagaraSystem> DestinationCircleNiagaraSystem;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Destination", meta=(ClampMin="0.01")) float DestinationNiagaraScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Destination", meta=(Units="cm")) float DestinationCircleHeightOffset = 6.f;
	/** Offset in the final CartPathPoint's local axes without moving the route endpoint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Destination", meta=(Units="cm")) FVector DestinationCircleOffset = FVector::ZeroVector;
	/** Played once at the destination circle when the cart arrives. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Destination|Arrival") TObjectPtr<UNiagaraSystem> ArrivalEffectSystem;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Destination|Arrival", meta=(ClampMin="0.01")) float ArrivalEffectScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Escort|Destination|Arrival", meta=(Units="cm")) float ArrivalEffectHeightOffset = 0.f;
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_State, Category="Escort|State") EWHCartEscortState State = EWHCartEscortState::Waiting;
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_Pushing, Category="Escort|State") bool bIsBeingPushed = false;
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_Health, Category="Escort|State") float CurrentHealth = 0.f;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="Escort|State") float DistanceAlongRoute = 0.f;
	/** Server copy of "the owning room is Active (or there is no room)". RoomState itself does not replicate. */
	UPROPERTY(BlueprintReadOnly, Replicated, Category="Escort|State") bool bRoomActive = false;
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Escort") void ApplyCartDamage(float Damage);
	UFUNCTION(BlueprintImplementableEvent, Category="Escort|Events") void OnEscortStateChanged(EWHCartEscortState NewState);
	UFUNCTION(BlueprintImplementableEvent, Category="Escort|Events") void OnPushChanged(bool bPushing);
	UFUNCTION(BlueprintImplementableEvent, Category="Escort|Events") void OnCartHealthChanged(float NewHealth, float InMaxHealth);

private:
	UFUNCTION() void OnRep_State();
	UFUNCTION() void OnRep_Pushing();
	UFUNCTION() void OnRep_Health();
	UFUNCTION() void HandleAnyDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser);
	void Advance(float DeltaTime);
	void TickClientSmoothing(float DeltaTime);
	void RefreshRoomReference();
	void ActivateWave(int32 Index);
	void FinishSuccess();
	void FinishFailure();
	void CheckFailureWaves();
	UWHRoomMonsterSpawnerComponent* FindSpawner(FName ComponentName) const;
	USplineComponent* ResolveRoute() const;
	void BuildRouteFromWaypoints();
	FRotator GetFacingRotationAtDistance(const USplineComponent* Spline, float Distance) const;
	void InitializeAutomaticWaves();
	void ActivateAutomaticWave(int32 Index);
	void CreateDestinationCircle();
	void PlayArrivalEffect();
	bool HasNearbyBlockingMonster() const;
	void SpawnLockedRewardChest();
	TWeakObjectPtr<UWHRoomComponent> Room;
	UPROPERTY(Transient) TObjectPtr<USphereComponent> InteractionProbe;
	UPROPERTY(Transient) TObjectPtr<AWHTreasureChest> CartRewardChest;
	TWeakObjectPtr<UStaticMeshComponent> DestinationCircle;
	TWeakObjectPtr<UNiagaraComponent> DestinationNiagara;
	float NextDestinationCircleRetryTime = 0.f;
	FVector DestinationCircleRouteEnd = FVector::ZeroVector;
	bool bHasDestinationCircleRouteEnd = false;
	bool bArrivalEffectPlayed = false;
	TSet<int32> ActivatedWaves;
	TArray<TWeakObjectPtr<USceneComponent>> AutomaticWavePoints;
	TArray<TWeakObjectPtr<UWHRoomMonsterSpawnerComponent>> AutomaticWaveSpawners;
	TSet<int32> ActivatedAutomaticWaves;
	FTimerHandle FailureCheckTimer;
	TWeakObjectPtr<APawn> ActivePusher;
	float ClientDistanceAlongRoute = 0.f;
	bool bClientRouteSmoothing = false;
	bool bClientRouteFallback = false;};
