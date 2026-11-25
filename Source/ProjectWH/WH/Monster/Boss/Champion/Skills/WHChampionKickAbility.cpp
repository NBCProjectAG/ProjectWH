#include "WHChampionKickAbility.h"
#include "WH/Monster/Audio/WHMonsterAudioComponent.h"
#include "WH/Monster/Boss/Shared/WHChampionPushComponent.h"
#include "WH/Monster/Boss/Champion/WHChampionCombatComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Monster/Hitbox/WHMonsterWeaponHitbox.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/Combat/WHDamageTypes.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayEffect.h"
#include "Engine/World.h"

UWHChampionKickAbility::UWHChampionKickAbility()
{
    InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
    const auto AttackTag = FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"));
    ActivationOwnedTags.AddTag(AttackTag);
    ActivationBlockedTags.AddTag(AttackTag);
    ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")));
    ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Staggered")));
}

void UWHChampionKickAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
    const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
    Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
    Monster = ActorInfo ? Cast<AWHMonsterCharacterBase>(ActorInfo->AvatarActor.Get()) : nullptr;
    auto* M = Monster.Get();
    auto* S = M ? M->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
    auto* AI = M ? Cast<AAIController>(M->GetController()) : nullptr;
    auto* Target = AI && AI->GetBlackboardComponent() ? Cast<AActor>(AI->GetBlackboardComponent()->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
    auto* Montage = S ? S->PushKickMontage.LoadSynchronous() : nullptr;
    if (!M || !M->HasAuthority() || M->IsDead() || !S || !IsValid(Target) || !Montage
        || !M->GetMesh()->DoesSocketExist(S->PushKickBone) || !M->GetMesh()->GetAnimInstance())
    { CancelKick(); return; }
    // 이미 크게 벗어난 대상을 향해 순간적으로 돌아서 발차기하지 않음
    const FVector ToTarget = Target->GetActorLocation() - M->GetActorLocation();
    if (ToTarget.Size2D() > S->PushKickMaxDistance
        || FMath::Abs(FMath::FindDeltaAngleDegrees(M->GetActorRotation().Yaw, ToTarget.Rotation().Yaw)) > 45.f
        || !CommitAbility(Handle, ActorInfo, ActivationInfo))
    { CancelKick(); return; }
    AI->StopMovement();
    auto* Move = M->GetCharacterMovement();
    Move->StopMovementImmediately();
    bSavedControllerYaw = M->bUseControllerRotationYaw;
    bSavedDesiredRotation = Move->bUseControllerDesiredRotation;
    bSavedOrientMovement = Move->bOrientRotationToMovement;
    bRotationSaved = true;
    M->bUseControllerRotationYaw = false;
    Move->bUseControllerDesiredRotation = false;
    Move->bOrientRotationToMovement = false;
    FootHitbox = NewObject<UWHMonsterWeaponHitbox>(M);
    FootHitbox->HitboxId = TEXT("Kick");
    FootHitbox->SetupAttachment(M->GetMesh(), S->PushKickBone);
    FootHitbox->SetRelativeLocation(S->PushKickOffset);
    FootHitbox->SetBoxExtent(S->PushKickExtent.ComponentMax(FVector(1.f)));
    FootHitbox->bDrawHitbox = S->bDrawPushKickHitbox;
    FootHitbox->RegisterComponent();
    FootHitbox->OnWeaponContact.AddUniqueDynamic(this, &ThisClass::ApplyKickHit);
    FootHitbox->BeginAttack();
    auto* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, NAME_None, Montage,
        FMath::Max(.1f, S->PushKickPlayRate), NAME_None, true);
    if (!Task) { CancelKick(); return; }
    Task->OnCompleted.AddDynamic(this, &ThisClass::FinishKick);
    Task->OnInterrupted.AddDynamic(this, &ThisClass::CancelKick);
    Task->OnCancelled.AddDynamic(this, &ThisClass::CancelKick);
    Task->ReadyForActivation();
}

void UWHChampionKickAbility::ApplyKickHit(const FHitResult& Hit)
{
    auto* M = Monster.Get();
    auto* Victim = Cast<ACharacter>(Hit.GetActor());
    auto* S = M ? M->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
    auto* ASC = Victim ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Victim) : nullptr;
    if (!IsActive() || !M || !M->HasAuthority() || M->IsDead() || !S || !Victim || !Victim->IsPlayerControlled()
        || !ASC || FWHCombatStatics::IsInvulnerable(ASC)
        || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(ChampionKickWall), false, M);
    Params.AddIgnoredActor(Victim);
    if (GetWorld()->LineTraceTestByChannel(M->GetActorLocation(), Victim->GetActorLocation(), ECC_Visibility, Params)) return;
    if (S->PushKickDamageMultiplier > 0.f)
    {
        auto Spec = MakeOutgoingGameplayEffectSpec(S->PushKickDamageEffect.LoadSynchronous());
        if (Spec.IsValid())
        {
            Spec.Data->SetSetByCallerMagnitude(WHDamageTags::SetByCaller_Coefficient, S->PushKickDamageMultiplier);
            Spec.Data->AddDynamicAssetTag(FGameplayTag::RequestGameplayTag(TEXT("Combat.Damage.Melee")));
            Spec.Data->GetContext().AddHitResult(Hit, true);
            ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
        }
    }
    UWHMonsterAudioComponent::Emit(M,TEXT("KickHit"),Victim->GetActorLocation());
    // 단순 Launch는 피격 루트 모션에 덮여 짧게 밀렸으므로 도착 거리를 직접 지정
    // 보스 BP의 돌진 최소거리까지 벌리고, 벽이 앞에 있으면 충돌로 멈춤
    if (!ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"))))
        UWHChampionPushComponent::PushToChargeRange(Victim, M, S->ApproachMinDistance, S->PushKickSpeed);
    UE_LOG(LogTemp, Log, TEXT("[ChampionKick] Hit %s"), *GetNameSafe(Victim));
}

void UWHChampionKickAbility::FinishKick() { EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false); }
void UWHChampionKickAbility::CancelKick() { EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true); }
void UWHChampionKickAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
    const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
    if (!IsEndAbilityValid(Handle, ActorInfo)) return;
    if (ScopeLockCount > 0) { Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled); return; }
    if (FootHitbox)
    {
        FootHitbox->EndAttack();
        FootHitbox->OnWeaponContact.RemoveAll(this);
        FootHitbox->DestroyComponent();
        FootHitbox = nullptr;
    }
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
