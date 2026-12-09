#include "WHCurseEffects.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/AbilitySystem/Effect/WHStatusEffectUIData.h"
#include "GameplayEffectComponents/BlockAbilityTagsGameplayEffectComponent.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"
#include "GameplayEffectComponents/ImmunityGameplayEffectComponent.h"
#include "Engine/Texture2D.h"
#include "NativeGameplayTags.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_CurseMagnitude, "Data.Room.Curse.Multiplier");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_CurseBasic, "State.Room.Curse.Blue.BasicSeal");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_CurseSkill1, "State.Room.Curse.Blue.Skill1Seal");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_CurseSkill2, "State.Room.Curse.Blue.Skill2Seal");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_CurseDash, "State.Room.Curse.Blue.DashSeal");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_CurseHealingPotion, "State.Room.Curse.Blue.PotionBlocked.Healing");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_CurseAllPotion, "State.Room.Curse.Blue.PotionBlocked.All");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_CurseReverseForwardBack, "State.Room.Curse.Blue.ReverseForwardBack");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_CurseReverseLeftRight, "State.Room.Curse.Blue.ReverseLeftRight");

UWHCurseEffect::UWHCurseEffect()
{
    DurationPolicy = EGameplayEffectDurationType::Infinite;
    StackingType = EGameplayEffectStackingType::None;
}
void UWHCurseEffect::ConfigureIcon(const TCHAR* Name)
{
    auto* UI = CreateDefaultSubobject<UWHStatusEffectUIData>(TEXT("CurseStatusIcon"));
    UI->Icon = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(FString::Printf(TEXT("/Game/WH/Maps/Dungeon/Blueprints/Content/Environment/Curse/Textures/T_Curse_%s.T_Curse_%s"), Name, Name)));
    UI->Type = EWHStatusEffectType::Debuff;
    GEComponents.Add(UI);
}
void UWHCurseEffect::ConfigureMultiplier(const FGameplayAttribute& Attribute)
{
    FGameplayModifierInfo Modifier;
    Modifier.Attribute = Attribute;
    Modifier.ModifierOp = EGameplayModOp::MultiplyCompound;
    FSetByCallerFloat Magnitude;
    Magnitude.DataTag = TAG_CurseMagnitude;
    Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(Magnitude);
    Modifiers.Add(Modifier);
}
void UWHCurseEffect::ConfigureBlock(const TCHAR* AbilityTag, const TCHAR* StateTag)
{
    auto* Block = CreateDefaultSubobject<UBlockAbilityTagsGameplayEffectComponent>(TEXT("CurseAbilityBlock"));
    FInheritedTagContainer Blocked;
    Blocked.AddTag(FGameplayTag::RequestGameplayTag(AbilityTag));
    Block->SetAndApplyBlockedAbilityTagChanges(Blocked);
    GEComponents.Add(Block);
    ConfigureState(StateTag);
}
void UWHCurseEffect::ConfigureState(const TCHAR* StateTag)
{
    auto* Tags = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("CurseState"));
    FInheritedTagContainer Granted;
    Granted.AddTag(FGameplayTag::RequestGameplayTag(StateTag));
    Tags->SetAndApplyTargetTagChanges(Granted);
    GEComponents.Add(Tags);
}
UWHCurseSlowEffect::UWHCurseSlowEffect() { ConfigureMultiplier(UWHCharacterAttributeSet::GetMoveSpeedAttribute()); ConfigureIcon(TEXT("Slow")); }
UWHCurseAttackEffect::UWHCurseAttackEffect() { ConfigureMultiplier(UWHCharacterAttributeSet::GetAttackPowerAttribute()); ConfigureIcon(TEXT("AttackDown")); }
UWHCurseDefenseEffect::UWHCurseDefenseEffect() { ConfigureMultiplier(UWHCharacterAttributeSet::GetDefenseAttribute()); ConfigureIcon(TEXT("DefenseDown")); }
UWHCurseBasicSealEffect::UWHCurseBasicSealEffect() { ConfigureBlock(TEXT("Ability.Attack.Basic"), TEXT("State.Room.Curse.Blue.BasicSeal")); ConfigureIcon(TEXT("BasicSeal")); }
UWHCurseSkill1SealEffect::UWHCurseSkill1SealEffect() { ConfigureBlock(TEXT("Ability.Skill1"), TEXT("State.Room.Curse.Blue.Skill1Seal")); ConfigureIcon(TEXT("Skill1Seal")); }
UWHCurseSkill2SealEffect::UWHCurseSkill2SealEffect() { ConfigureBlock(TEXT("Ability.Skill2"), TEXT("State.Room.Curse.Blue.Skill2Seal")); ConfigureIcon(TEXT("Skill2Seal")); }
UWHCurseDashSealEffect::UWHCurseDashSealEffect() { ConfigureBlock(TEXT("Ability.Movement.Dash"), TEXT("State.Room.Curse.Blue.DashSeal")); ConfigureIcon(TEXT("DashSeal")); }
UWHCursePotionBlockEffect::UWHCursePotionBlockEffect() { ConfigureState(TEXT("State.Room.Curse.Blue.PotionBlocked.Healing")); ConfigureIcon(TEXT("PotionBlocked")); }
UWHCurseAllPotionBlockEffect::UWHCurseAllPotionBlockEffect() { ConfigureState(TEXT("State.Room.Curse.Blue.PotionBlocked.All")); ConfigureIcon(TEXT("PotionBlocked")); }
UWHCurseReverseForwardBackEffect::UWHCurseReverseForwardBackEffect() { ConfigureState(TEXT("State.Room.Curse.Blue.ReverseForwardBack")); ConfigureIcon(TEXT("ReverseMovement")); }
UWHCurseReverseLeftRightEffect::UWHCurseReverseLeftRightEffect() { ConfigureState(TEXT("State.Room.Curse.Blue.ReverseLeftRight")); ConfigureIcon(TEXT("ReverseMovement")); }
UWHCurseProtectionEffect::UWHCurseProtectionEffect() { ConfigureMultiplier(UWHCharacterAttributeSet::GetDamageTakenMultiplierAttribute()); }
UWHCurseArcherEnrageEffect::UWHCurseArcherEnrageEffect() { ConfigureMultiplier(UWHCharacterAttributeSet::GetAttackPowerAttribute()); }
UWHCurseFullProtectionEffect::UWHCurseFullProtectionEffect()
{
    auto* Tags = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("EscortInvulnerability"));
    FInheritedTagContainer Granted;
    Granted.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Buff.Invulnerable")));
    Tags->SetAndApplyTargetTagChanges(Granted);
    GEComponents.Add(Tags);
    auto* Immunity = CreateDefaultSubobject<UImmunityGameplayEffectComponent>(TEXT("EscortDamageImmunity"));
    FGameplayTagContainer Damage;
    Damage.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Combat.Damage")));
    Damage.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Damage.Type")));
    Immunity->ImmunityQueries.Add(FGameplayEffectQuery::MakeQuery_MatchAnyEffectTags(Damage));
    GEComponents.Add(Immunity);
}
