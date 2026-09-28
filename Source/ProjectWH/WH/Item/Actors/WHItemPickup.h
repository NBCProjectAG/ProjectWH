//WHItemPickup.h

#pragma once

#include "CoreMinimal.h"
#include "GridInventoryPickup.h"
#include "WHItemPickup.generated.h"

/**
 * 일반 아이템과 유물의 수집 대상을 분기한다.
 * 겹침 검사와 Pickup 수량 처리는 부모 클래스가 담당한다.
 */
UCLASS(Blueprintable)
class PROJECTWH_API AWHItemPickup : public AGridInventoryPickup
{
	GENERATED_BODY()

protected:
	virtual int32 ReceiveItems_Implementation(
		APawn* Pawn,
		FName InDefinitionId,
		int32 RequestedCount) override;
};