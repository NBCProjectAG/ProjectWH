#include "WHChampionCombatComponent.h"
#include "WH/Monster/Boss/Champion/Skills/WHChampionBackstepAbility.h"
#include "WH/Monster/Boss/Champion/Skills/WHChampionTripleStompAbility.h"
#include "WH/Monster/Boss/Champion/Skills/WHChampionKickAbility.h"
#include "WH/Monster/Boss/Champion/Skills/WHChampionJumpSlamAbility.h"
#include "WH/Monster/Boss/Champion/Skills/WHChampionPhaseTwoAbility.h"
#include "AbilitySystemGlobals.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "Engine/World.h"

UWHChampionCombatComponent::UWHChampionCombatComponent()
{
	// 설정만 보관하고 행동 판단은 전투 태스크에서 처리
    PrimaryComponentTick.bCanEverTick = false;
    BackstepMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/WH/Monster/BP/Anima/Champion/Mixamo/AM_Champion_Backstep_RM.AM_Champion_Backstep_RM")));
    PhaseTwoRoarMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/WH/Monster/BP/Anima/Champion/Phase2/AM_Champion_GrandRoar.AM_Champion_GrandRoar")));
    JumpSlamMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/WH/Monster/BP/Anima/Champion/Phase2/AM_Champion_JumpSlam.AM_Champion_JumpSlam")));
    JumpSlamDamageEffect = TSoftClassPtr<UGameplayEffect>(FSoftObjectPath(TEXT("/Game/WH/AbilitySystem/GE_WHBasicDamage.GE_WHBasicDamage_C")));
    TripleStompMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/WH/Monster/BP/Anima/Champion/Phase2/AM_Champion_TripleStomp_Timed.AM_Champion_TripleStomp_Timed")));
    TripleStompDamageEffect = JumpSlamDamageEffect;
    PushKickAbilityClass = UWHChampionKickAbility::StaticClass();
    PushKickMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(TEXT("/Game/WH/Monster/BP/Anima/Champion/Melee/AM_Champion_PushKick.AM_Champion_PushKick")));
    PushKickDamageEffect = TSoftClassPtr<UGameplayEffect>(FSoftObjectPath(TEXT("/Game/WH/AbilitySystem/GE_WHBasicDamage.GE_WHBasicDamage_C")));
    SetIsReplicatedByDefault(true);
    ChargeStompAnimation = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/WH/Monster/BP/Anima/Champion/Charge/AS_Champion_Stomp.AS_Champion_Stomp")));
    ChargeWallFallAnimation = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/WH/Monster/BP/Anima/Champion/Charge/AS_Champion_ChargeWallImpact.AS_Champion_ChargeWallImpact")));
    BattleEntranceAnimation = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(
        TEXT("/Game/WH/Monster/BP/Anima/Champion/Charge/AS_Champion_BattleEntrance_RM_Prototype.AS_Champion_BattleEntrance_RM_Prototype")));
}

FGameplayAbilitySpecHandle UWHChampionCombatComponent::GetApproachHandle(UAbilitySystemComponent* ASC)
{
	return GetOrGrant(ASC, ApproachAbilityClass);
}

FGameplayAbilitySpecHandle UWHChampionCombatComponent::GetChargeFollowupHandle(UAbilitySystemComponent* ASC)
{
	return GetOrGrant(ASC, ChargeFollowupAbilityClass);
}

FGameplayAbilitySpecHandle UWHChampionCombatComponent::GetOrGrant(UAbilitySystemComponent* ASC, TSubclassOf<UGameplayAbility> AbilityClass)
{
	if (!ASC || !GetOwner()->HasAuthority() || !AbilityClass) return {};
	if (const auto* Spec = ASC->FindAbilitySpecFromClass(AbilityClass)) return Spec->Handle;
	GrantedASC = ASC;
	const auto Handle = ASC->GiveAbility(FGameplayAbilitySpec(AbilityClass, 1));
	GrantedHandles.Add(Handle);
	return Handle;
}

void UWHChampionCombatComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (GrantedASC.IsValid() && GetOwner()->HasAuthority())
	{
		for (const auto Handle : GrantedHandles) GrantedASC->ClearAbility(Handle);
	}
	Super::EndPlay(Reason);
}

void UWHChampionCombatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHChampionCombatComponent, EntranceState);
    DOREPLIFETIME(UWHChampionCombatComponent, bPhaseTwo);
}

void UWHChampionCombatComponent::BeginEntrance()
{
    if (!GetOwner()->HasAuthority()) return;
    auto* Animation = BattleEntranceAnimation.LoadSynchronous();
    if (!Animation) return;
    EntranceState.bPlaying = true;
    EntranceState.StartedAt = GetWorld()->GetTimeSeconds();
    EntranceEndsAt = EntranceState.StartedAt + Animation->GetPlayLength() / FMath::Max(.1f, EntrancePlayRate);
    OnRep_EntranceState();
    GetOwner()->ForceNetUpdate();
}

void UWHChampionCombatComponent::EndEntrance()
{
    if (!GetOwner()->HasAuthority() || !EntranceState.bPlaying) return;
    EntranceState.bPlaying = false;
    OnRep_EntranceState();
    GetOwner()->ForceNetUpdate();
}

void UWHChampionCombatComponent::UpdateEntrance()
{
    if (GetOwner()->HasAuthority() && EntranceState.bPlaying && GetWorld()->GetTimeSeconds() >= EntranceEndsAt)
        EndEntrance();
}

void UWHChampionCombatComponent::OnRep_EntranceState()
{
    auto* Character = Cast<ACharacter>(GetOwner());
    auto* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
    if (!Anim) return;
    if (EntranceMontage) Anim->Montage_Stop(.2f, EntranceMontage);
    EntranceMontage = nullptr;
    if (!EntranceState.bPlaying) return;
    auto* Animation = BattleEntranceAnimation.LoadSynchronous();
    if (!Animation) return;
    const auto* GameState = GetWorld()->GetGameState();
    const double Now = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    const float Position = FMath::Max(0., Now - EntranceState.StartedAt) * FMath::Max(.1f, EntrancePlayRate);
    if (Position >= Animation->GetPlayLength()) return;
    EntranceMontage = Anim->PlaySlotAnimationAsDynamicMontage(Animation, EntranceSlot, .2f, .2f,
        FMath::Max(.1f, EntrancePlayRate), 1, -1.f, Position);
}

FGameplayAbilitySpecHandle UWHChampionCombatComponent::GetPushKickHandle(UAbilitySystemComponent* ASC)
{
    return bEnablePushKickCombo ? GetOrGrant(ASC, PushKickAbilityClass) : FGameplayAbilitySpecHandle();
}

void UWHChampionCombatComponent::UpdatePhaseTwoRequest()
{
    if (!GetOwner()->HasAuthority() || bPhaseTwo) return;
    const auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
    if (!ASC) return;
    const float Health = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute());
    const float MaxHealth = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute());
    if (Health > 0.f && MaxHealth > 0.f && Health <= MaxHealth * FMath::Clamp(PhaseTwoHealthRatio, .01f, 1.f))
        bPhaseTwoPending = true;
}
FGameplayAbilitySpecHandle UWHChampionCombatComponent::GetPhaseTwoHandle(UAbilitySystemComponent* ASC)
{
    return GetOrGrant(ASC, UWHChampionPhaseTwoAbility::StaticClass());
}
void UWHChampionCombatComponent::CompletePhaseTwo()
{
    if (!GetOwner()->HasAuthority() || bPhaseTwo) return;
    bPhaseTwo = true;
    bPhaseTwoPending = false;
    GetOwner()->ForceNetUpdate();
    OnPhaseTwoStarted.Broadcast();
}

FGameplayAbilitySpecHandle UWHChampionCombatComponent::GetJumpSlamHandle(UAbilitySystemComponent* ASC)
{
    return bEnableJumpSlam && bPhaseTwo ? GetOrGrant(ASC, UWHChampionJumpSlamAbility::StaticClass()) : FGameplayAbilitySpecHandle();
}

FGameplayAbilitySpecHandle UWHChampionCombatComponent::GetTripleStompHandle(UAbilitySystemComponent* ASC)
{
    return bEnableTripleStomp && bPhaseTwo ? GetOrGrant(ASC,UWHChampionTripleStompAbility::StaticClass()) : FGameplayAbilitySpecHandle();
}

FGameplayAbilitySpecHandle UWHChampionCombatComponent::GetBackstepHandle(UAbilitySystemComponent* ASC)
{
    return bEnableHazardBackstep ? GetOrGrant(ASC,UWHChampionBackstepAbility::StaticClass()) : FGameplayAbilitySpecHandle();
}
