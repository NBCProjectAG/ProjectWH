#pragma once

#include "CoreMinimal.h"

class UProceduralMeshComponent;

namespace WHLichCastingSeal
{
    // Plane is expressed in the mesh component's local space. Split separates the two halves.
    void Draw(UProceduralMeshComponent& Mesh, int32 Section, const FTransform& Plane,
        float Radius, float Reveal, float Split = 0.f);
}
