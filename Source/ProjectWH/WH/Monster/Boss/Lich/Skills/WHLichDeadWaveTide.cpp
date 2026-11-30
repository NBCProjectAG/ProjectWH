#include "WHLichDeadWave.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"

void UWHLichDeadWave::DrawTide(int32 Stage,float Age,float Radius)
{
    constexpr int32 Lanes=23;
    constexpr int32 Columns=2*Lanes-1;
    constexpr int32 Rows=49;

    if (!TideSurface)
    {
        TideSurface=NewObject<UProceduralMeshComponent>(GetOwner(),TEXT("DeadTideSurface"));
        TideSurface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        TideSurface->SetCanEverAffectNavigation(false);
        TideSurface->SetCastShadow(false);
        TideSurface->RegisterComponent();
    }
    // Local vertices keep the moving surface anchored at the cast's ground position.
    TideSurface->SetWorldLocation(CastState.Ground);
    const bool Show=Age>-.32f;
    if (TideSurface->GetProcMeshSection(Stage)) TideSurface->SetMeshSectionVisible(Stage,Show);
    if (!Show) return;
    const float Rise=FMath::SmoothStep(-.32f,.68f,Age);
    const float Peak=FMath::Max(10.f,float(TideHeights[Stage]));
    const float Head=FMath::Max(38.f,Radius);
    TArray<FVector> V,N;
    TArray<FVector2D> UV;
    TArray<FLinearColor> Colors;
    TArray<int32> Indices;
    const bool Create=TideSurface->GetProcMeshSection(Stage)==nullptr;
    V.Reserve(Columns*Rows); N.Reserve(Columns*Rows); UV.Reserve(Columns*Rows); Colors.Reserve(Columns*Rows);
    for (int32 I=0;I<Columns;++I)
    {
        const float U=float(I)/(Columns-1);
        const float Yaw=CastState.Yaw+(U-.5f)*Spread;
        const FVector Out=FRotator(0,Yaw,0).Vector();
        const float Stop=CastState.StopDistances[Stage*Lanes+I/2];
        const float Front=Stop<0?Head:FMath::Min(Head,Stop);
        const float Wall=Stop<0?1.f:1.f-FMath::SmoothStep(Stop,Stop+Speed*.35f,Radius);
        const float Edge=.64f+.36f*FMath::Sin(PI*U);
        const float Chop=.94f+.045f*FMath::Sin(U*22+Age*3)+.035f*FMath::Sin(U*38-Age*4.3f);
        const float H=Peak*Rise*Wall*Edge*Chop;
        const float endTaper = FMath::SmoothStep(0.f,.13f,FMath::Min(U,1.f-U));
        const float pitch = FMath::SmoothStep(.38f,1.35f,Age+.08f*FMath::Sin(U*11.f));
        // Both boundaries meet at the tips while the leading toe stays on the damage front.
        const float crescentWidth = FMath::Max(0.f,FMath::Sin(PI*U));
        const float span = .23f * crescentWidth * FMath::Min(FMath::Max(Width,Peak*1.26f), FMath::Max(25.f,Front*.46f));
        FVector section[Rows];
        float elevations[Rows];
        for (int32 J=0; J<Rows; ++J)
        {
            const float t = float(J)/(Rows-1);
            const float elevation = FMath::Square(FMath::Sin(PI*t));
            // Retract the middle of the face and roll the narrow lip back over the toe.
            const float lip = FMath::Exp(-FMath::Square((t-.555f)/.094f));
            const float curl = pitch*(.18f+.085f*Stage)*lip;
            const float hollow = FMath::Sin(PI*elevation);
            const float x = (t-1.f)*1.48f - .50f*hollow + .20f*elevation + 1.25f*curl;
            elevations[J] = elevation * (1.f-.13f*curl);
            section[J] = Out*FMath::Max(2.f,Front+x*span)
                + FVector::UpVector*(1.f+H*endTaper*elevations[J]);
        }
        for (int32 J=0;J<Rows;++J)
        {
            V.Add(section[J]);
            const FVector Tangent=section[FMath::Min(J+1,Rows-1)]-section[FMath::Max(J-1,0)];
            N.Add(FVector::CrossProduct(Tangent,FVector::CrossProduct(FVector::UpVector,Out)).GetSafeNormal());
            UV.Add(FVector2D(U*8.f,float(J)/(Rows-1)));
            const float Foam=FMath::SmoothStep(.78f,1.f,elevations[J]);
            Colors.Emplace(Foam,Wall*Rise,elevations[J],1.f);
            if (Create && I>0 && J>0)
            {
                const int32 D=I*Rows+J;
                Indices.Append({D-Rows-1,D-Rows,D,D-Rows-1,D,D-1});
            }
        }
    }
    if (Create)
    {
        TideSurface->CreateMeshSection_LinearColor(Stage,V,Indices,N,UV,Colors,{},false,false);
        TideSurface->SetMaterial(Stage,TideMaterial);
    }
    else TideSurface->UpdateMeshSection_LinearColor(Stage,V,N,UV,Colors,{},false);
}
