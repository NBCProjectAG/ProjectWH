#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GridEquipmentActorComponent.generated.h"
class UGridInventoryComponent;
class APawn;

USTRUCT(BlueprintType)
struct GRIDINVENTORYRUNTIME_API FGridEquipmentActorDefinition
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TSubclassOf<AActor> ActorClass;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Socket;
    /** Empty uses ACharacter::GetMesh(). Otherwise exact skeletal mesh component name on the Pawn. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName MeshComponentName;
};
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FGridEquipmentActorChanged, FGuid, InstanceId, AActor*, Actor);

/** Optional server-side equipment visuals. Add beside Inventory on PlayerState. ActorClass implements its own combat behavior. */
UCLASS(Blueprintable, ClassGroup=(Inventory), meta=(BlueprintSpawnableComponent))
class GRIDINVENTORYRUNTIME_API UGridEquipmentActorComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UGridEquipmentActorComponent();
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment") TMap<FName, FGridEquipmentActorDefinition> EquipmentActors;
    UPROPERTY(BlueprintAssignable, Category="Equipment") FGridEquipmentActorChanged OnActorEquipped;
    /** Called on server before destroying the actor. Use for game-specific cleanup. */
    UPROPERTY(BlueprintAssignable, Category="Equipment") FGridEquipmentActorChanged OnActorUnequipped;
    UFUNCTION(BlueprintPure, Category="Equipment") AActor* GetEquipmentActor(FGuid InstanceId) const;
    UFUNCTION(BlueprintCallable, Category="Equipment") void RefreshEquipmentActors();
protected:
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
private:
    UPROPERTY(Transient) TObjectPtr<UGridInventoryComponent> Inventory;
    UPROPERTY(Transient) TWeakObjectPtr<APawn> AttachedPawn;
    UPROPERTY(Transient) TMap<FGuid, TObjectPtr<AActor>> Actors;
    bool bRefreshing = false;
    void RemoveActor(FGuid Id);
};
