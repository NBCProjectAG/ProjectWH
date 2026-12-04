#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "WHLichReaperTrail.generated.h"

class UAnimSequence;
class USkeletalMeshComponent;

UCLASS(Transient)
class UWHLichReaperTrail : public UProceduralMeshComponent
{
    GENERATED_BODY()

public:
    UWHLichReaperTrail(const FObjectInitializer& ObjectInitializer);
    void ReleaseCrescent();
    void Start(USkeletalMeshComponent& Visual, UAnimSequence& Animation, float Position, float EmitStart, float EmitStop, float ReleaseTime=0.f, FVector LocalDirection=FVector::ForwardVector);

private:
    struct FPose
    {
        float Time;
        FTransform Weapon;
    };

    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
    void Draw(float Position);
    void DrawGather(float Position,const FTransform& Weapon);
    void UpdateHeldCrescent(float Position, const FTransform& Weapon);
    float ReleaseTime = 0.f;
    FVector LocalDirection = FVector::ForwardVector;
    bool bGatherEnergy=false;

    TWeakObjectPtr<USkeletalMeshComponent> Source;
    TWeakObjectPtr<UAnimSequence> SourceAnimation;
    TArray<FPose> History;
    FPose Previous{ -1.f, FTransform::Identity };
    float StartTime = 0.f;
    float StopTime = 0.f;
    double ExpiresAt = 0.;
    TArray<FVector> Vertices;
    TArray<FLinearColor> Colors;
};
