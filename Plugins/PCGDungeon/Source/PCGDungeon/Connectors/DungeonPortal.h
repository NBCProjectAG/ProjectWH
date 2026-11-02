#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DungeonPortal.generated.h"

class UBoxComponent;

/** One-way portal. The server owns its target; the BP supplies its appearance. */
UCLASS(Blueprintable)
class PCGDUNGEON_API ADungeonPortal : public AActor
{
	GENERATED_BODY()
public:
	ADungeonPortal();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Dungeon|Portal")
	TObjectPtr<UBoxComponent> TriggerVolume;

	UPROPERTY(Replicated, BlueprintReadOnly, Category="Dungeon|Portal")
	int32 TargetNodeId = INDEX_NONE;

	UPROPERTY(ReplicatedUsing=OnRep_Active, BlueprintReadOnly, Category="Dungeon|Portal")
	bool bActive = false;

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Dungeon|Portal")
	void SetActive(bool bInActive);

	UFUNCTION(BlueprintImplementableEvent, Category="Dungeon|Portal")
	void OnActivationChanged(bool bIsActive);

private:
	void ApplyActiveState();

	UFUNCTION()
	void OnRep_Active();
};
