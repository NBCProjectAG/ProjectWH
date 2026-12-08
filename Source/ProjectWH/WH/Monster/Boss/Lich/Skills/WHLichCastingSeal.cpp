#include "WHLichCastingSeal.h"
#include "ProceduralMeshComponent.h"

void WHLichCastingSeal::Draw(UProceduralMeshComponent& Mesh, int32 Section, const FTransform& Plane,
    float Radius, float Reveal, float Split)
{
    constexpr int32 Segments = 32;
    if (Reveal <= KINDA_SMALL_NUMBER)
    {
        if (Mesh.IsMeshSectionVisible(Section)) Mesh.SetMeshSectionVisible(Section, false);
        return;
    }

    const FProcMeshSection* Existing = Mesh.GetProcMeshSection(Section);
    const bool bCreate = !Existing || Existing->ProcVertexBuffer.IsEmpty();
    TArray<FVector> Points;
    TArray<FVector2D> UV;
    TArray<int32> Indices;
    Points.Reserve(4 * (Segments + 1));
    UV.Reserve(4 * (Segments + 1));
    for (int32 Half = 0; Half < 2; ++Half)
    {
        const int32 First = Points.Num();
        for (int32 Step = 0; Step <= Segments; ++Step)
        {
            const float Angle = PI * (Half + Reveal * Step / Segments);
            const FVector2D Axis(FMath::Cos(Angle), FMath::Sin(Angle));
            for (const float Band : { .36f, 1.f })
            {
                const FVector2D P = Axis * Band;
                UV.Add(FVector2D(.5, .5) + P * .5);
                Points.Add(Plane.TransformPosition(FVector(P.X * Radius,
                    P.Y * Radius + (Half == 0 ? Split : -Split), 0)));
            }
            if (bCreate && Step > 0)
            {
                const int32 K = First + 2 * Step;
                Indices.Append({K-2,K-1,K, K,K-1,K+1});
            }
        }
    }
    if (bCreate) Mesh.CreateMeshSection_LinearColor(Section, Points, Indices, {}, UV, {}, {}, false);
    else Mesh.UpdateMeshSection_LinearColor(Section, Points, {}, UV, {}, {});
    Mesh.SetMeshSectionVisible(Section, true);
}
