#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GridInventoryPickup.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UPrimitiveComponent;
class APawn;

/**
 * 서버 권한으로 동작하는 월드 Pickup.
 * 기본 수집 대상은 Pawn의 PlayerState에 있는 GridInventoryComponent다.
 */
UCLASS(Blueprintable)
class GRIDINVENTORYRUNTIME_API AGridInventoryPickup : public AActor
{
    GENERATED_BODY()

public:
    AGridInventoryPickup();

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup")
    TObjectPtr<USphereComponent> Trigger;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup")
    TObjectPtr<UStaticMeshComponent> Mesh;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category = "Pickup")
    FName DefinitionId;

    UPROPERTY(
        EditAnywhere,
        BlueprintReadOnly,
        Replicated,
        Category = "Pickup",
        meta = (ClampMin = "1"))
    int32 Count = 1;

    /**
     * 실제 아이템 전달 처리.
     *
     * 기본 구현은 GridInventoryComponent에 아이템을 추가한다.
     * Blueprint에서 재정의하여 다른 보관 컴포넌트로 전달할 수 있다.
     *
     * 반환값은 실제로 전달된 아이템 개수다.
     */
    UFUNCTION(
        BlueprintNativeEvent,
        BlueprintCallable,
        BlueprintAuthorityOnly,
        Category = "Pickup")
    int32 ReceiveItems(
        APawn* Pawn,
        FName InDefinitionId,
        int32 RequestedCount);

    /**
     * 서버가 실제 겹침 상태를 확인한 뒤 아이템을 수집한다.
     */
    UFUNCTION(
        BlueprintCallable,
        BlueprintAuthorityOnly,
        Category = "Pickup")
    int32 TryCollect(APawn* Pawn);

    virtual void GetLifetimeReplicatedProps(
        TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
    bool bCollecting = false;

    UFUNCTION()
    void Overlap(
        UPrimitiveComponent* Overlapped,
        AActor* OtherActor,
        UPrimitiveComponent* OtherComp,
        int32 OtherBodyIndex,
        bool bFromSweep,
        const FHitResult& SweepResult);
};