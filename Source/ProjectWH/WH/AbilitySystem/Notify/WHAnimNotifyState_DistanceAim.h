#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "WHAnimNotifyState_DistanceAim.generated.h"

class UAnimMontage;

// Place only over the Aim section of the archer montage. No per-character state is stored here.
UCLASS(meta=(DisplayName="WH Distance Aim"))
class PROJECTWH_API UWHAnimNotifyState_DistanceAim : public UAnimNotifyState
{
    GENERATED_BODY()
public:
    UWHAnimNotifyState_DistanceAim();
    UFUNCTION(BlueprintCallable, Category="Aim")
    static UWHAnimNotifyState_DistanceAim* InstallOnMontage(UAnimMontage* Montage);
    UPROPERTY(EditAnywhere, Category="Aim", meta=(ClampMin="0")) float NearDistance = 180.f;
    UPROPERTY(EditAnywhere, Category="Aim", meta=(ClampMin="1")) float FarDistance = 1500.f;
    UPROPERTY(EditAnywhere, Category="Aim", meta=(ClampMin="0.1")) float NearAimSeconds = 0.3f;
    virtual void NotifyBegin(USkeletalMeshComponent*, UAnimSequenceBase*, float, const FAnimNotifyEventReference&) override;
    virtual void NotifyEnd(USkeletalMeshComponent*, UAnimSequenceBase*, const FAnimNotifyEventReference&) override;
};
