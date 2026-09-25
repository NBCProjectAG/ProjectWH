#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GridInventoryPickup.generated.h"
class USphereComponent;
class UStaticMeshComponent;
class UPrimitiveComponent;
class APawn;

/** Optional server-authoritative walk-over pickup. Uses the overlapping Pawn's PlayerState inventory. */
UCLASS(Blueprintable)
class GRIDINVENTORYRUNTIME_API AGridInventoryPickup : public AActor
{
    GENERATED_BODY()
public:
    AGridInventoryPickup();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Pickup") TObjectPtr<USphereComponent> Trigger;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Pickup") TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category="Pickup") FName DefinitionId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category="Pickup", meta=(ClampMin="1")) int32 Count = 1;
    /** Server checks actual overlap and transfers only the accepted quantity. No arbitrary client grant RPC. */
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Pickup") int32 TryCollect(APawn* Pawn);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
private:
    bool bCollecting = false;
    UFUNCTION() void Overlap(UPrimitiveComponent* Overlapped, AActor* OtherActor, UPrimitiveComponent* OtherComp,
        int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
};
