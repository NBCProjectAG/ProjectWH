#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "WHZombieDiveImpact.generated.h"

// 뛰어들기 몽타주에서 몸통이 바닥에 닿는 프레임에 넣는다.
UCLASS()
class PROJECTWH_API UWHZombieDiveImpact : public UAnimNotify
{
    GENERATED_BODY()
    virtual void Notify(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation,
        const FAnimNotifyEventReference& EventReference) override;
};
