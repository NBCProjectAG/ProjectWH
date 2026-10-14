#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHItemEffectVisualActor.generated.h"

class APawn;
class UDecalComponent;
class UMaterialBillboardComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
struct FStreamableHandle;

USTRUCT(BlueprintType)
struct FWHItemVisualState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) TObjectPtr<APawn> TargetPawn = nullptr;
	UPROPERTY(BlueprintReadOnly) float DefenseRadius = 0.f;
	UPROPERTY(BlueprintReadOnly) bool bZombieAura = false;
	UPROPERTY(BlueprintReadOnly) float SuppressionRadius = 0.f;
	UPROPERTY(BlueprintReadOnly) float PlagueRadius = 0.f;
	UPROPERTY(BlueprintReadOnly) bool bPsychoAura = false;
	UPROPERTY(BlueprintReadOnly) bool bSealAura = false;
	UPROPERTY(BlueprintReadOnly) int32 GrimoireStacks = 0;
	UPROPERTY(BlueprintReadOnly) double PsychoHitAt = -1000.;
	UPROPERTY(BlueprintReadOnly) double SealActivatedAt = -1000.;
};

// An item-owned cosmetic actor. State replicates with pawn relevancy; rendering stays local.
UCLASS(NotBlueprintable)
class PROJECTWH_API AWHItemEffectVisualActor : public AActor
{
	GENERATED_BODY()
public:
	AWHItemEffectVisualActor();
	// Existing aura assets/rendering code are retained; gameplay currently displays ground decals only.
	static bool AreCharacterAurasVisible();
#if WITH_DEV_AUTOMATION_TESTS
	static bool bShowCharacterAurasForTests;
#endif
	UFUNCTION(BlueprintCallable, Category = "WH|Item|Visual")
	void SetEffectState(APawn* Pawn, float DefenseRadius, bool bZombieAura, float SuppressionRadius = 0.f);
	UFUNCTION(BlueprintCallable, Category = "WH|Item|Visual")
	void SetVisualState(const FWHItemVisualState& State);
	UFUNCTION(BlueprintPure, Category = "WH|Item|Visual")
	FWHItemVisualState GetEffectState() const { return VisualState; }
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Destroyed() override;
private:
	friend class FWHItemVisualLifecycleTest;
	friend class FWHItemVisualCandidatesTest;
	friend class FWHItemVisualOptimizationTest;
	friend class FWHItemVisualStreamingTest;
	UPROPERTY(ReplicatedUsing = OnRep_VisualState) FWHItemVisualState VisualState;
	UPROPERTY() TSoftObjectPtr<UMaterialInterface> GroundMaterial;
	UPROPERTY() TSoftObjectPtr<UMaterialInterface> ZombieMaterial;
	UPROPERTY() TSoftObjectPtr<UMaterialInterface> SuppressionGroundMaterial;
	UPROPERTY() TSoftObjectPtr<UMaterialInterface> SuppressionAuraMaterial;
	UPROPERTY() TSoftObjectPtr<UMaterialInterface> PlagueGroundMaterial;
	UPROPERTY() TSoftObjectPtr<UMaterialInterface> PlagueAuraMaterial;
	UPROPERTY() TSoftObjectPtr<UMaterialInterface> PsychoMaterial;
	UPROPERTY() TSoftObjectPtr<UMaterialInterface> SealMaterial;
	UPROPERTY() TSoftObjectPtr<UMaterialInterface> GrimoireMaterial;
	UPROPERTY(Transient) TObjectPtr<UDecalComponent> GroundDecal;
	UPROPERTY(Transient) TObjectPtr<UMaterialBillboardComponent> ZombieBillboard;
	UPROPERTY(Transient) TObjectPtr<UDecalComponent> SuppressionDecal;
	UPROPERTY(Transient) TObjectPtr<UMaterialBillboardComponent> SuppressionBillboard;
	UPROPERTY(Transient) TObjectPtr<UDecalComponent> PlagueDecal;
	UPROPERTY(Transient) TObjectPtr<UMaterialBillboardComponent> PlagueBillboard;
	UPROPERTY(Transient) TObjectPtr<UMaterialBillboardComponent> PsychoBillboard;
	UPROPERTY(Transient) TObjectPtr<UMaterialBillboardComponent> SealBillboard;
	UPROPERTY(Transient) TObjectPtr<UMaterialBillboardComponent> GrimoireBillboard;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> PsychoMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SealMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GrimoireMID;
	TSharedPtr<FStreamableHandle> MaterialLoadHandle;
	TArray<FSoftObjectPath> LoadingMaterialPaths;
	TSet<FSoftObjectPath> FailedMaterialLoads;
	TWeakObjectPtr<APawn> GroundTracePawn;
	FVector LastTraceFoot = FVector::ZeroVector;
	FHitResult CachedGroundHit;
	double NextGroundTraceAt = 0.;
	bool bHasGroundTrace = false;
	bool bGroundVisible = false;
	float LastPsychoPulse = -1.f;
	float LastSealPulse = -1.f;
	int32 LastGrimoireStacks = INDEX_NONE;
#if WITH_DEV_AUTOMATION_TESTS
	uint32 GroundTraceCount = 0;
#endif
	UFUNCTION() void OnRep_VisualState();
	void OnMaterialsLoaded();
	void CancelMaterialLoad();
	void RefreshVisuals();
	void UpdatePlacement();
};
