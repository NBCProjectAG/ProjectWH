// WHItemUseComponent.h

// WHItemUseComponent.h

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHItemUseComponent.generated.h"

class AGridInventoryPickup;
class AWHRelicOrb;
class UGridInventoryComponent;
struct FGameplayTagContainer;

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
	void RequestDropRelic(FGuid RelicInstanceId);

	// 아이템 사용 Fragment의 사용 금지 태그. 사용 Fragment가 없으면 nullptr. (퀵슬롯 표시용)
	static const FGameplayTagContainer* FindBlockedOwnerTags(
		const UGridInventoryComponent* Inventory,
		FName DefinitionId);

	// 일반 아이템의 버리기 방식.
	UPROPERTY(EditDefaultsOnly, Category = "WH|Item Drop")
	EWHItemDropBehavior DropBehavior =
		EWHItemDropBehavior::SpawnWorldPickup;

	// 유물의 버리기 방식. 일반 아이템 설정과 별개입니다.
	UPROPERTY(EditDefaultsOnly, Category = "WH|Relic Drop")
	EWHItemDropBehavior RelicDropBehavior =
		EWHItemDropBehavior::SpawnWorldPickup;

	// 버린 유물은 이 유물 오브로 떨군다 (누구나 F로 주울 수 있음).
	UPROPERTY(
		EditDefaultsOnly,
		Category = "WH|Relic Drop",
		meta = (
			EditCondition =
			"RelicDropBehavior == EWHItemDropBehavior::SpawnWorldPickup"))
	TSubclassOf<AWHRelicOrb> RelicOrbClass;

	// 일반 아이템 픽업 클래스.
	UPROPERTY(
		EditDefaultsOnly,
		Category = "WH|Item Drop",
		meta = (
			EditCondition =
			"DropBehavior == EWHItemDropBehavior::SpawnWorldPickup"))
	TSubclassOf<AGridInventoryPickup> PickupClass;

	UPROPERTY(
		EditDefaultsOnly,
		Category = "WH|Item Drop",
		meta = (
			ClampMin = "100.0",
			EditCondition =
			"DropBehavior == EWHItemDropBehavior::SpawnWorldPickup || RelicDropBehavior == EWHItemDropBehavior::SpawnWorldPickup"))
	float DropDistance = 180.0f;

	UPROPERTY(
		EditDefaultsOnly,
		Category = "WH|Item Drop",
		meta = (
			EditCondition =
			"DropBehavior == EWHItemDropBehavior::SpawnWorldPickup || RelicDropBehavior == EWHItemDropBehavior::SpawnWorldPickup"))
	float DropHeight = 0.0f;

private:
	UFUNCTION(Server, Reliable)
	void ServerUseItem(FGuid ItemInstanceId);

	UFUNCTION(Server, Reliable)
	void ServerDropItem(FGuid ItemInstanceId);

	UFUNCTION(Server, Reliable)
	void ServerDropRelic(FGuid RelicInstanceId);

	void UseItemOnServer(FGuid ItemInstanceId);
	void DropItemOnServer(FGuid ItemInstanceId);
	void DropRelicOnServer(FGuid RelicInstanceId);
};