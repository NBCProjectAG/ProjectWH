#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "WHAnimNotifyState_LoadArrow.generated.h"
class UAnimSequence;

/** Per-animation arrow handoff. No mutable playback state is shared between characters. */
UCLASS(meta=(DisplayName="WH Load Arrow"))
class PROJECTWH_API UWHAnimNotifyState_LoadArrow : public UAnimNotifyState
{
 GENERATED_BODY()
public:
 UWHAnimNotifyState_LoadArrow();
 UPROPERTY(EditAnywhere, Category="Arrow") FName HandComponentName = TEXT("ArrowInHand");
 UPROPERTY(EditAnywhere, Category="Arrow") FName NockedComponentName = TEXT("ArrowNocked");
 UPROPERTY(EditAnywhere, Category="Arrow") FName BowComponentName = TEXT("Bow");
 UPROPERTY(EditAnywhere, Category="Arrow") float RevealTime = 0.3f;
 UPROPERTY(EditAnywhere, Category="Arrow") float NockTime = 0.6f;
 UPROPERTY(EditAnywhere, Category="Arrow") float SampleRate = 30.f;
 UPROPERTY(EditAnywhere, Category="Arrow") TArray<FTransform> HandRelativeKeys;
 UPROPERTY(EditAnywhere, Category="Arrow") TObjectPtr<UAnimSequence> BowAnimation;
 // Aim/recoil reuse the same clock without changing the approved hand-arrow offset.
 UPROPERTY(EditAnywhere, Category="Bow Sync") bool bBowOnly = false;
 // Negative keeps the nocked arrow visible; otherwise hides it at this source-animation time.
 UPROPERTY(EditAnywhere, Category="Bow Sync") float ReleaseTime = -1.f;
 // Also lets the editor scrub both props against a paused character for visual inspection.
 UFUNCTION(BlueprintCallable, Category="Arrow") void PreviewAtTime(USkeletalMeshComponent* MeshComp, float Time) const;
 UFUNCTION(BlueprintCallable, Category="Arrow") static UWHAnimNotifyState_LoadArrow* InstallOnSequence(UAnimSequence* Sequence, UAnimSequence* BowSequence, const TArray<FTransform>& Keys);
 virtual void NotifyBegin(USkeletalMeshComponent*, UAnimSequenceBase*, float, const FAnimNotifyEventReference&) override;
 virtual void NotifyTick(USkeletalMeshComponent*, UAnimSequenceBase*, float, const FAnimNotifyEventReference&) override;
 virtual void NotifyEnd(USkeletalMeshComponent*, UAnimSequenceBase*, const FAnimNotifyEventReference&) override;
 virtual FString GetNotifyName_Implementation() const override { return bBowOnly ? (ReleaseTime < 0.f ? TEXT("WH Aim Bow") : TEXT("WH Release Bow")) : TEXT("WH Load Arrow"); }
private:
 void Apply(USkeletalMeshComponent* MeshComp, float Time) const;
};
