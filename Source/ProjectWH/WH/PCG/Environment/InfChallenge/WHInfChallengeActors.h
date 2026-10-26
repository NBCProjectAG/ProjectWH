#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WH/Interaction/WHInteractableComponent.h"
#include "WH/Interaction/WHLootComponent.h"
#include "WHInfChallengeActors.generated.h"

class UWHRoomInfChallengeComponent;
class UStaticMeshComponent;
class UBoxComponent;
class USoundBase;
class UNiagaraSystem;

UCLASS(ClassGroup=(WH))
class PROJECTWH_API UWHInfCageInteractableComponent : public UWHInteractableComponent
{
	GENERATED_BODY()
public:
	UWHInfCageInteractableComponent();
	virtual bool CanInteract(const APawn* Instigator) const override;
	virtual void Interact(APawn* Instigator) override;
};

/** 교체 가능한 감옥 외형과 문. 승강은 방의 공통 LiftRoot가 담당합니다. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHInfChallengeCage : public AActor
{
	GENERATED_BODY()
public:
	AWHInfChallengeCage();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly) void OpenForReward(bool bBreak);
	UWHRoomInfChallengeComponent* FindChallenge() const;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> SceneRoot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> CageMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> DoorHinge;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> DoorMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UBoxComponent> InteractionBounds;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UWHInfCageInteractableComponent> Interaction;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Door") float OpenAngle = 95.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Door", meta=(ClampMin="1")) float DoorSpeed = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Door") TObjectPtr<UStaticMesh> BrokenMesh;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Sound") TObjectPtr<USoundBase> DoorOpenSound;
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_Door) bool bOpen = false;
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_Door) bool bBroken = false;
private:
	UFUNCTION() void OnRep_Door();
	float CurrentAngle = 0.f;
	bool bDoorVisualInitialized = false;
	bool bPreviousOpen = false;
};

UCLASS(ClassGroup=(WH))
class PROJECTWH_API UWHInfChestLootComponent : public UWHLootComponent
{
	GENERATED_BODY()
public:
	UWHInfChestLootComponent();
	virtual bool CanInteract(const APawn* Instigator) const override;
	virtual void Interact(APawn* Instigator) override;
};

UCLASS(Blueprintable)
class PROJECTWH_API AWHInfChallengeChest : public AActor
{
	GENERATED_BODY()
public:
	AWHInfChallengeChest();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	virtual void Tick(float DeltaSeconds) override;
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly) bool ActivateReward(const FDataTableRowHandle& Profile, FName Grade);
	bool IsEligible(const APawn* Pawn) const;
	void MarkOpened(APlayerState* Player);
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Lid;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UBoxComponent> InteractionBounds;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UWHInfChestLootComponent> Loot;
	UPROPERTY(BlueprintReadOnly, Replicated) TArray<TObjectPtr<APlayerState>> EligiblePlayers;
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_Visual) TArray<TObjectPtr<APlayerState>> OpenedPlayers;
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_Visual) FName RewardGrade;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Effects") TMap<FName, TObjectPtr<UNiagaraSystem>> GradeEffects;
	UFUNCTION(BlueprintImplementableEvent) void OnLocalOpenedChanged(bool bOpened);
	UFUNCTION(BlueprintImplementableEvent) void OnRewardReady(FName Grade);
private:
	UFUNCTION() void OnRep_Visual();
	bool bLocalOpened = false;
	FName LocalGrade;
	UPROPERTY(Transient) TObjectPtr<class UNiagaraComponent> RewardEffect;
};
