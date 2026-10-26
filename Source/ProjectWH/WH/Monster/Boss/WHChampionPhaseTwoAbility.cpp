#include "WHChampionPhaseTwoAbility.h"
#include "WHChampionCombatComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AIController.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

UWHChampionPhaseTwoAbility::UWHChampionPhaseTwoAbility()
{
    InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
    ActivationOwnedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking")));
    ActivationOwnedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Buff.Invulnerable")));
    ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking")));
    ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")));
    ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Staggered")));
}
void UWHChampionPhaseTwoAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
    const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
    Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
    Monster = ActorInfo ? Cast<AWHMonsterCharacterBase>(ActorInfo->AvatarActor.Get()) : nullptr;
    auto* M = Monster.Get();
    auto* S = M ? M->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
    auto* Montage = S ? S->PhaseTwoRoarMontage.LoadSynchronous() : nullptr;
    if (!M || !M->HasAuthority() || M->IsDead() || !S || !S->IsPhaseTwoPending() || !Montage
        || !M->GetMesh()->GetAnimInstance() || !CommitAbility(Handle, ActorInfo, ActivationInfo))
    { CancelRoar(); return; }
    if (auto* AI = Cast<AAIController>(M->GetController())) AI->StopMovement();
    auto* Move = M->GetCharacterMovement();
    Move->StopMovementImmediately();
    bSavedControllerYaw = M->bUseControllerRotationYaw;
    bSavedDesiredRotation = Move->bUseControllerDesiredRotation;
    bSavedOrientMovement = Move->bOrientRotationToMovement;
    bRotationSaved = true;
    M->bUseControllerRotationYaw = false;
    Move->bUseControllerDesiredRotation = false;
    Move->bOrientRotationToMovement = false;
    auto* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, NAME_None, Montage,
        FMath::Max(.1f, S->PhaseTwoRoarPlayRate), NAME_None, true);
    if (!Task) { CancelRoar(); return; }
    Task->OnCompleted.AddDynamic(this, &ThisClass::FinishRoar);
    Task->OnInterrupted.AddDynamic(this, &ThisClass::CancelRoar);
    Task->OnCancelled.AddDynamic(this, &ThisClass::CancelRoar);
    Task->ReadyForActivation();
    if (IsActive()) S->OnPhaseTwoRoarStarted.Broadcast();
}
void UWHChampionPhaseTwoAbility::FinishRoar()
{
    if (Monster.IsValid() && !Monster->IsDead())
        if (auto* S = Monster->FindComponentByClass<UWHChampionCombatComponent>()) S->CompletePhaseTwo();
    EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}
void UWHChampionPhaseTwoAbility::CancelRoar()
{
    EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}
void UWHChampionPhaseTwoAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
    const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
    if (!IsEndAbilityValid(Handle, ActorInfo)) return;
    if (ScopeLockCount > 0) { Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled); return; }
    if (bRotationSaved && Monster.IsValid())
    {
        Monster->bUseControllerRotationYaw = bSavedControllerYaw;
        Monster->GetCharacterMovement()->bUseControllerDesiredRotation = bSavedDesiredRotation;
        Monster->GetCharacterMovement()->bOrientRotationToMovement = bSavedOrientMovement;
    }
    bRotationSaved = false;
    Monster.Reset();
    Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
