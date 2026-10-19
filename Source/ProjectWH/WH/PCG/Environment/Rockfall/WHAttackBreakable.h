#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "WHAttackBreakable.generated.h"

class AActor;

// 공격을 판정하는 쪽에서 명중 정보를 전달하는 공통 접점이다.
UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UWHAttackBreakable : public UInterface
{
	GENERATED_BODY()
};

class PROJECTWH_API IWHAttackBreakable
{
	GENERATED_BODY()

public:
	virtual bool NotifyAttackHit(AActor* Attacker, const FVector& HitLocation,
		const FVector& AttackDirection) = 0;
};
