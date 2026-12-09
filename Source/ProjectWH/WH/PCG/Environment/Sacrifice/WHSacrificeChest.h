#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHSacrificeChest.generated.h"
class UWHRoomSacrificeComponent;
class UStaticMeshComponent;
class UWHSacrificeChestInteractionComponent;
class USceneComponent;
class APlayerState;
class UMaterialInterface;

/** One persistent chest. Only VisualRoot sinks; the actor/network identity remains unchanged. */
UCLASS()
class PROJECTWH_API AWHSacrificeChest : public AActor
{
	GENERATED_BODY()
public:
	AWHSacrificeChest();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;
	void MarkOpened(APlayerState* Player);
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> SceneRoot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> VisualRoot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> LidHinge;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> LidMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UWHSacrificeChestInteractionComponent> Interaction;
	/** 열기 전 평소 발광 + 열 때 빛줄기 연출 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<class UWHChestGlowComponent> Glow;
	UPROPERTY(BlueprintReadOnly, Replicated) TObjectPtr<UWHRoomSacrificeComponent> Ritual;
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing=OnRep_OpenedPlayers) TArray<TObjectPtr<APlayerState>> OpenedPlayers;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Chest") TObjectPtr<UStaticMesh> ClosedBaseMesh;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Chest") TObjectPtr<UStaticMesh> ClosedLidMesh;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Chest") TObjectPtr<UMaterialInterface> LidMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Chest") float LidOpenAngle = -75.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ritual|Chest", meta=(ClampMin="1.0")) float LidOpenSpeed = 120.f;
	UFUNCTION(BlueprintImplementableEvent, Category="Ritual|Chest") void OnLocalOpenedChanged(bool bOpened);
	void SetRitual(UWHRoomSacrificeComponent* InRitual);
private:
	UFUNCTION() void OnRep_OpenedPlayers();
	void UpdateOpenedVisual();
	bool bLocalOpened = false;
	bool bLocalGlow = false;
	float CurrentLidAngle = 0.f;
};
