#pragma once

#include "CoreMinimal.h"
#include "NativeGameplayTags.h"
#include "WHHUDMessages.generated.h"

class APlayerController;

namespace WHHUDMessageTags
{
    PROJECTWH_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SkillCooldownRequested);
}

/** Payload for Message.UI.SkillCooldown.Requested. Local presentation only. */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHHUDSkillCooldownMessage
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD")
    TObjectPtr<APlayerController> TargetPlayer = nullptr;

    /** 0 = Skill1, 1 = Skill2. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD")
    int32 SkillIndex = INDEX_NONE;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD")
    float Duration = 0.f;
};

