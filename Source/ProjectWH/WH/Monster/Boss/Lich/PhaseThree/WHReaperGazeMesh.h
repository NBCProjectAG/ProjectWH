#pragma once
#include "Components/SkeletalMeshComponent.h"
#include "WHReaperGazeMesh.generated.h"

UCLASS()
class UWHReaperGazeMesh : public USkeletalMeshComponent
{
    GENERATED_BODY()
public:
    TWeakObjectPtr<class UWHLichCombatAI> Combat;
protected:
    virtual void FinalizeBoneTransform() override;
private:
    int32 Neck = INDEX_NONE, Head = INDEX_NONE;
    TArray<int32> NeckBranch, HeadBranch;
    FVector2D AimAngles = FVector2D::ZeroVector;
};
