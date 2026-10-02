//WHItemPickup.h

#pragma once

#include "CoreMinimal.h"
#include "GridInventoryPickup.h"
#include "WH/Item/Types/WHItemStatTypes.h"
#include "WH/Item/Components/WHRelicComponent.h"
#include "WHItemPickup.generated.h"

/**
 * 일반 아이템과 유물의 수집 대상을 분기한다.
 * 겹침 검사와 Pickup 수량 처리는 부모 클래스가 담당한다.
 */
UCLASS(Blueprintable)
class PROJECTWH_API AWHItemPickup : public AGridInventoryPickup
{
	GENERATED_BODY()
	
public:
	// 서버: 드롭할 아이템 데이터를 복사하고 수집 대기 상태로 만듭니다.
	bool InitializeDroppedItem(
		FName InDefinitionId,
		int32 InCount,
		const FWHItemInstanceStatsStruct* EquipmentStats);
	
	// 서버: 유물 한 개의 상태를 보관하고 수집 대기 상태로 만듭니다.
	bool InitializeDroppedRelic(const FWHRelicEntry& InEntry);

	// 원본 인벤토리에서 제거한 뒤 호출합니다.
	void ActivatePickup();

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
	
	// 서버에서만 보관하는 드롭 유물의 상태입니다.
	UPROPERTY(Transient)
	FWHRelicEntry PreparedRelic;

	bool bRelicStatePrepared = false;

	bool bEquipmentStatsPrepared = false;
	bool bAwaitingInventoryRemoval = false;
	bool bCanCollect = false;
};