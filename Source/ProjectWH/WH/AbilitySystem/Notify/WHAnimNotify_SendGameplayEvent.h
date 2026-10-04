#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "GameplayTagContainer.h"
#include "WHAnimNotify_SendGameplayEvent.generated.h"

/**
 * Reusable Anim Notify: fires a GameplayEvent (UAbilitySystemBlueprintLibrary::SendGameplayEventToActor)
 * to the mesh's owning actor when this notify is hit during montage playback. Drop it on any
 * AnimMontage timeline and set EventTag — no C++ needed per-montage. Pair with
 * UAbilityTask_WaitGameplayEvent in a GameplayAbility to react to the exact animation frame
 * (e.g. "launch the projectile now" partway through a cast montage).
 */
UCLASS(meta = (DisplayName = "WH Send Gameplay Event"))
class PROJECTWH_API UWHAnimNotify_SendGameplayEvent : public UAnimNotify
{
	GENERATED_BODY()

public:
	UWHAnimNotify_SendGameplayEvent();

	UPROPERTY(EditAnywhere, Category = "WH|Notify")
	FGameplayTag EventTag;

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;

#if WITH_EDITOR
	virtual FString GetNotifyName_Implementation() const override;
#endif
};
