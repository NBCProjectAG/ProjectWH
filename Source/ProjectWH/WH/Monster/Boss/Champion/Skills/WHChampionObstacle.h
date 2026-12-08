#pragma once

#include "Components/PrimitiveComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "WH/Combat/WHProjectile.h"

namespace WHChampionObstacle
{
inline bool IsProjectile(const FHitResult& Hit)
{
    const UPrimitiveComponent* Component = Hit.GetComponent();
    const AActor* Actor = Hit.GetActor();
    return (Component && Component->GetCollisionObjectType() == ECC_GameTraceChannel1)
        || Cast<AWHProjectile>(Actor)
        || (Actor && Actor->FindComponentByClass<UProjectileMovementComponent>());
}
}
