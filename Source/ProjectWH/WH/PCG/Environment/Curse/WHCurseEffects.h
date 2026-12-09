#pragma once
#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "WHCurseEffects.generated.h"

/** Room-owned effects; no shared GAS or character implementation is modified. */
UCLASS(Abstract)
class PROJECTWH_API UWHCurseEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    UWHCurseEffect();
protected:
    void ConfigureIcon(const TCHAR* Name);
    void ConfigureMultiplier(const FGameplayAttribute& Attribute);
    void ConfigureBlock(const TCHAR* AbilityTag, const TCHAR* StateTag);
    void ConfigureState(const TCHAR* StateTag);
};
UCLASS() class PROJECTWH_API UWHCurseSlowEffect : public UWHCurseEffect { GENERATED_BODY() public: UWHCurseSlowEffect(); };
UCLASS() class PROJECTWH_API UWHCurseAttackEffect : public UWHCurseEffect { GENERATED_BODY() public: UWHCurseAttackEffect(); };
UCLASS() class PROJECTWH_API UWHCurseDefenseEffect : public UWHCurseEffect { GENERATED_BODY() public: UWHCurseDefenseEffect(); };
UCLASS() class PROJECTWH_API UWHCurseBasicSealEffect : public UWHCurseEffect { GENERATED_BODY() public: UWHCurseBasicSealEffect(); };
UCLASS() class PROJECTWH_API UWHCurseSkill1SealEffect : public UWHCurseEffect { GENERATED_BODY() public: UWHCurseSkill1SealEffect(); };
UCLASS() class PROJECTWH_API UWHCurseSkill2SealEffect : public UWHCurseEffect { GENERATED_BODY() public: UWHCurseSkill2SealEffect(); };
UCLASS() class PROJECTWH_API UWHCurseDashSealEffect : public UWHCurseEffect { GENERATED_BODY() public: UWHCurseDashSealEffect(); };
/** Item use (WHItemUseComponent) rejects items whose BlockedOwnerTags match these states: healing potions only / every potion. */
UCLASS() class PROJECTWH_API UWHCursePotionBlockEffect : public UWHCurseEffect { GENERATED_BODY() public: UWHCursePotionBlockEffect(); };
UCLASS() class PROJECTWH_API UWHCurseAllPotionBlockEffect : public UWHCurseEffect { GENERATED_BODY() public: UWHCurseAllPotionBlockEffect(); };
/** The room adds a reversed movement mapping on the owning client while this state is present: forward/back (Y) / left/right (X). */
UCLASS() class PROJECTWH_API UWHCurseReverseForwardBackEffect : public UWHCurseEffect { GENERATED_BODY() public: UWHCurseReverseForwardBackEffect(); };
UCLASS() class PROJECTWH_API UWHCurseReverseLeftRightEffect : public UWHCurseEffect { GENERATED_BODY() public: UWHCurseReverseLeftRightEffect(); };
UCLASS() class PROJECTWH_API UWHCurseProtectionEffect : public UWHCurseEffect { GENERATED_BODY() public: UWHCurseProtectionEffect(); };
UCLASS() class PROJECTWH_API UWHCurseFullProtectionEffect : public UWHCurseEffect { GENERATED_BODY() public: UWHCurseFullProtectionEffect(); };
UCLASS() class PROJECTWH_API UWHCurseArcherEnrageEffect : public UWHCurseEffect { GENERATED_BODY() public: UWHCurseArcherEnrageEffect(); };
