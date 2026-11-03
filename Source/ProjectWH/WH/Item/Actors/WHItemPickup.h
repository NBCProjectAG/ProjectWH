//WHItemPickup.h

#pragma once

#include "CoreMinimal.h"
#include "GridInventoryPickup.h"
#include "WH/Item/Types/WHItemStatTypes.h"
#include "WHItemPickup.generated.h"

class UWHItemPickupInteractableComponent;

/**
 * 일반 아이템과 유물의 수집 대상을 분기한다.
 * 닿기만 해도 줍던 부모의 겹침 줍기는 끄고 F(상호작용)로 줍는다. 수량 처리는 부모와 같다.
 * (버린 유물은 이 픽업이 아니라 AWHRelicOrb로 떨군다)
 */
UCLASS(Blueprintable)
class PROJECTWH_API AWHItemPickup : public AGridInventoryPickup
{
	GENERATED_BODY()

public:
	AWHItemPickup();

	// 서버: 드롭할 아이템 데이터를 복사하고 수집 대기 상태로 만듭니다.
	bool InitializeDroppedItem(
		FName InDefinitionId,
		int32 InCount,
		const FWHItemInstanceStatsStruct* EquipmentStats);

	// 원본 인벤토리에서 제거한 뒤 호출합니다.
	void ActivatePickup();

	// F로 주울 수 있는지 (클라 안내 표시 + 서버 검증)
	bool CanPickup(const APawn* Pawn) const;

	// 서버: F로 줍기
	void TryPickup(APawn* Pawn);

protected:
	virtual void BeginPlay() override;
	
	virtual int32 ReceiveItems_Implementation(
		APawn* Pawn,
		FName InDefinitionId,
		int32 RequestedCount) override;
	
private:
	// 서버에서만 사용하는 전달용 옵션 기록.
	// Pickup의 Count가 여러 개라면 장비별 기록을 하나씩 보관합니다.
	UPROPERTY(Transient)
	TArray<FWHItemInstanceStatsStruct> PreparedEquipment;

	UPROPERTY(VisibleAnywhere, Category = "WH|Pickup")
	TObjectPtr<UWHItemPickupInteractableComponent> Interactable;

	bool bEquipmentStatsPrepared = false;
	bool bAwaitingInventoryRemoval = false;
	bool bCanCollect = false;
};