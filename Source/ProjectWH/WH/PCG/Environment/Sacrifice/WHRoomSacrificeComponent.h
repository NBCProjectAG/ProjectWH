#pragma once

#include "CoreMinimal.h"
#include "Components/SphereComponent.h"
#include "Engine/DataTable.h"
#include "TimerManager.h"
#include "WHRoomSacrificeComponent.generated.h"

class UWHRoomComponent;
class UWHRoomMonsterSpawnerComponent;
class UWHSacrificeParticipantComponent;
class AWHSacrificeChest;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UDecalComponent;
class UMaterialInterface;
class UNiagaraSystem;
class UNiagaraComponent;
class UWHRitualDebugWidget;

UENUM(BlueprintType)
enum class EWHSacrificeState : uint8 { Waiting, Running, Completing, RewardReady };

UENUM(BlueprintType)
enum class EWHSacrificeDeathResult : uint8 { None, Offering, Outside, WrongType, Completion };

USTRUCT()
struct FWHRitualDeathCue
{
	GENERATED_BODY()
	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> Niagara;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Glow;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Material;
	float Started = 0.f;
	bool bAccepted = false;
};

USTRUCT(BlueprintType)
struct FWHRitualRewardRule
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.0")) float WithinSeconds = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Grade = TEXT("Default");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(RowType="WHLootTableRowStruct")) FDataTableRowHandle LootProfile;
};

USTRUCT(BlueprintType)
struct FWHRitualSpawnerStart
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName SpawnerComponentName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.0")) float StartDelay = 0.f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWHRitualChanged);

/** Reusable room rule. The sphere previews the exact horizontal ritual radius in the editor. */
UCLASS(ClassGroup=(WH), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHRoomSacrificeComponent : public USphereComponent
{
	GENERATED_BODY()
public:
	UWHRoomSacrificeComponent();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnRegister() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Circle", meta=(ClampMin="1.0",Units="cm")) float InitialRadius = 1000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Circle", meta=(ClampMin="1.0",Units="cm")) float FinalRadius = 110.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Circle", meta=(ClampMin="1.0",Units="cm")) float DeathHeightTolerance = 250.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Sacrifice", meta=(ClampMin="1")) int32 RequiredSacrifices = 15;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Sacrifice") TArray<TSubclassOf<AActor>> EligibleActorClasses;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Sacrifice") bool bIncludeChildClasses = true;
	/** Additional actor tags: all listed tags must be present. Empty classes + empty tags is invalid. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Sacrifice") TArray<FName> RequiredActorTags;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Sacrifice", meta=(ClampMin="0.1")) float CorpseLifetime = 1.5f;
	/** Named spawners are validated before starting. Empty supports externally registered offerings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Spawners", meta=(TitleProperty="SpawnerComponentName")) TArray<FWHRitualSpawnerStart> SpawnerSchedule;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Reward", meta=(TitleProperty="Grade")) TArray<FWHRitualRewardRule> RewardRules;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Reward") FName FallbackGrade = TEXT("Default");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Reward", meta=(RowType="WHLootTableRowStruct")) FDataTableRowHandle FallbackLootProfile;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Chest") TSubclassOf<AWHSacrificeChest> ChestClass;
	/** Optional room component whose mesh pivot and rotation mark the spawned chest mesh pose. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Chest") FName ChestPreviewComponentName = TEXT("SacrificeChestPreview");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Chest", meta=(ClampMin="0.1")) float ChestTransitionDuration = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Chest", meta=(ClampMin="1.0")) float ChestSinkDepth = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Visual") TObjectPtr<UMaterialInterface> CircleMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Visual") TObjectPtr<UMaterialInterface> AbsorbMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Visual") TObjectPtr<UMaterialInterface> DeathGlowMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Visual") TObjectPtr<UNiagaraSystem> OfferingVFX;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Visual") TObjectPtr<UNiagaraSystem> NonOfferingVFX;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Visual", meta=(ClampMin="0.2")) float DeathVFXDuration = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Visual") FLinearColor OfferingColor = FLinearColor(1.f,.075f,.012f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Visual") FLinearColor NonOfferingColor = FLinearColor(.12f,.34f,.46f);
	/** Temporary developer overlay. Only local players in this room see it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Debug") bool bShowDebugCounter = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Spawn Awareness") bool bFacePlayersOnSpawn = true;
	/** Affects only monsters registered to this ritual, never the shared monster/AI defaults. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Spawn Awareness", meta=(ClampMin="0.0",Units="cm")) float SpawnSightRadius = 2800.f;
	/** Calibrated to the alpha artwork so the drawn outer ring matches the gameplay radius. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Visual", meta=(ClampMin="0.1",ClampMax="1.0")) float TextureRadiusFraction = .9f;
	/** Half-depth of the downward decal volume. Increase if the floor varies more in height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Visual", meta=(ClampMin="1.0",Units="cm")) float CircleProjectionDepth = 160.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Visual") FLinearColor StartColor = FLinearColor(.72f,.69f,.58f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Visual") FLinearColor EndColor = FLinearColor(.55f,.025f,.008f);
	/** Standalone preview/test rooms can opt in; generated dungeon rooms are initialized by progression. */
	UPROPERTY(EditAnywhere, Category="Ritual|Testing") bool bInitializeStandalonePreview = false;
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_Ritual, Category="Ritual|State") EWHSacrificeState State = EWHSacrificeState::Waiting;
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_Ritual, Category="Ritual|State") int32 SacrificeCount = 0;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="Ritual|State") float StartServerTime = 0.f;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="Ritual|State") float CompletionServerTime = 0.f;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="Ritual|State") float CompletionElapsed = 0.f;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="Ritual|State") FName SelectedRewardGrade;
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_Ritual, Category="Ritual|State") EWHSacrificeDeathResult LastDeathResult = EWHSacrificeDeathResult::None;
	UPROPERTY(BlueprintReadOnly, Replicated, Category="Ritual|State") TObjectPtr<AWHSacrificeChest> Chest;
	UPROPERTY(BlueprintAssignable, Category="Ritual|Events") FWHRitualChanged OnRitualChanged;

	UFUNCTION(BlueprintPure, Category="Ritual") float GetCurrentRadius() const;
	UFUNCTION(BlueprintPure, Category="Ritual") float GetElapsedSeconds() const;
	UFUNCTION(BlueprintPure, Category="Ritual") bool IsEligibleActor(const AActor* Actor) const;
	UFUNCTION(BlueprintPure, Category="Ritual") bool IsInsideCircle(FVector Position) const;
	UFUNCTION(BlueprintPure, Category="Ritual") bool CanStart(const APawn* Instigator) const;
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ritual") bool TryStart(APawn* Instigator);
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ritual") void RegisterParticipant(AActor* Actor);
	UFUNCTION(BlueprintCallable, Category="Ritual|Debug") void SetDebugCounterVisible(bool bEnableCounter);
	bool IsLocalViewerInRoom(const APawn* Pawn) const;
	void HandleParticipantDeath(UWHSacrificeParticipantComponent* Participant, const FVector& Position);
	bool AcceptDeath(UWHSacrificeParticipantComponent* Participant, const FVector& Position);
	bool SelectReward(float Seconds, FDataTableRowHandle& Profile, FName& Grade) const;
	bool ValidateSettings(FString& Reason) const;
	UWHRoomComponent* GetRoom() const { return Room.Get(); }
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	void SpawnChestAfterRoomPlacement(UWHRoomComponent* InitializedRoom);
	UFUNCTION() void OnRep_Ritual();
	UFUNCTION(NetMulticast, Reliable) void MulticastAbsorb(FVector_NetQuantize Position);
	UFUNCTION(NetMulticast, Reliable) void MulticastDeathVisual(FVector_NetQuantize Position, EWHSacrificeDeathResult Result);
	void CompleteRitual();
	void StopSpawners();
	void StartScheduledSpawner(FName ComponentName);
	void UpdateVisuals();
	void UpdateDebugWidgets();
	void ConfigureSpawnAwareness(AActor* Actor);
	bool ValidateSpawnerSettings(FString& Reason) const;
	float ServerTime() const;
	TWeakObjectPtr<UWHRoomComponent> Room;
	TSet<TWeakObjectPtr<AActor>> CountedActors;
	TArray<FTimerHandle> SpawnerTimers;
	FTimerHandle RewardTimer;
	FDataTableRowHandle ChosenProfile;
	UPROPERTY(Transient) TObjectPtr<UDecalComponent> Circle;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CircleMID;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Wisps;
	UPROPERTY(Transient) TArray<FWHRitualDeathCue> DeathCues;
	UPROPERTY(Transient) TArray<TObjectPtr<UWHRitualDebugWidget>> DebugWidgets;
	TArray<FVector> WispStarts;
	TArray<float> WispStartTimes;
	float PulseUntil = 0.f;
	float NextWidgetScan = 0.f;
};
