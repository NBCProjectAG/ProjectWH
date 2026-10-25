#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHSacrificeChest.generated.h"
class UWHRoomSacrificeComponent;
class UStaticMeshComponent;
class UWHSacrificeChestInteractionComponent;
class USceneComponent;

/** One persistent chest. Only VisualRoot sinks; the actor/network identity remains unchanged. */
UCLASS()
class PROJECTWH_API AWHSacrificeChest : public AActor
{
	GENERATED_BODY()
public:
	AWHSacrificeChest();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> SceneRoot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> VisualRoot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UWHSacrificeChestInteractionComponent> Interaction;
	UPROPERTY(BlueprintReadOnly, Replicated) TObjectPtr<UWHRoomSacrificeComponent> Ritual;
	void SetRitual(UWHRoomSacrificeComponent* InRitual);
};
