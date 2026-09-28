// WHItemUseComponent.h

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHItemUseComponent.generated.h"

class AGridInventoryPickup;

UENUM(BlueprintType)
enum class EWHItemDropBehavior : uint8
{
	DestroyItem UMETA(DisplayName = "아이템 삭제"),
	SpawnWorldPickup UMETA(DisplayName = "월드 Pickup 생성")
};

UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHItemUseComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHItemUseComponent();

	void RequestUseItem(FGuid ItemInstanceId);
	void RequestDropItem(FGuid ItemInstanceId);

	UPROPERTY(EditDefaultsOnly, Category = "WH|Item Drop")
	EWHItemDropBehavior DropBehavior = EWHItemDropBehavior::SpawnWorldPickup;

	UPROPERTY(
		EditDefaultsOnly,
		Category = "WH|Item Drop",
		meta = (EditCondition = "DropBehavior == EWHItemDropBehavior::SpawnWorldPickup"))
	TSubclassOf<AGridInventoryPickup> PickupClass;

	UPROPERTY(
		EditDefaultsOnly,
		Category = "WH|Item Drop",
		meta = (ClampMin = "100.0", EditCondition = "DropBehavior == EWHItemDropBehavior::SpawnWorldPickup"))
	float DropDistance = 180.0f;
	
	UPROPERTY(
	EditDefaultsOnly,
	Category = "WH|Item Drop",
	meta = (EditCondition = "DropBehavior == EWHItemDropBehavior::SpawnWorldPickup"))
	float DropHeight = 0.0f;

private:
	UFUNCTION(Server, Reliable)
	void ServerUseItem(FGuid ItemInstanceId);

	UFUNCTION(Server, Reliable)
	void ServerDropItem(FGuid ItemInstanceId);

	void UseItemOnServer(FGuid ItemInstanceId);
	void DropItemOnServer(FGuid ItemInstanceId);
};