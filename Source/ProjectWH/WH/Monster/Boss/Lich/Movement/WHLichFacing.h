#pragma once

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"

namespace WHLichFacing
{
// The imported lich faces mesh-local +Y. The Blueprint supplies its rotation on the capsule.
inline FVector Forward(const AActor& Owner)
{
    const ACharacter* Character = Cast<ACharacter>(&Owner);
    if (Character && Character->GetMesh())
    {
        const FVector Facing = Character->GetMesh()->GetRightVector().GetSafeNormal2D();
        if (!Facing.IsNearlyZero()) return Facing;
    }
    return Owner.GetActorForwardVector().GetSafeNormal2D();
}
}
