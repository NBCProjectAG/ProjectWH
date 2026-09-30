


#include "WHMonsterMeleeAbility.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GameplayEffect.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "WH/Combat/WHCombatStatics.h"

UWHMonsterMeleeAbility::UWHMonsterMeleeAbility()
{
    // 몬스터마다 능력 인스턴스 생성
    InstancingPolicy =
        EGameplayAbilityInstancingPolicy::InstancedPerActor;

    // AI 공격은 서버에서 실행
    NetExecutionPolicy =
        EGameplayAbilityNetExecutionPolicy::ServerOnly;

    const FGameplayTag AttackingTag =
        FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"));

    // 공격 중 중복 공격 방지
    ActivationOwnedTags.AddTag(AttackingTag);
    ActivationBlockedTags.AddTag(AttackingTag);

    ActivationBlockedTags.AddTag(
        FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")));

    ActivationBlockedTags.AddTag(
        FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Staggered")));
}

void UWHMonsterMeleeAbility::ActivateAbility(
    const FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo,
    const FGameplayAbilityActivationInfo ActivationInfo,
    const FGameplayEventData* TriggerEventData)
{
    Super::ActivateAbility(
        Handle, ActorInfo, ActivationInfo, TriggerEventData);

    AWHMonsterCharacterBase* Monster = ActorInfo
        ? Cast<AWHMonsterCharacterBase>(ActorInfo->AvatarActor.Get())
        : nullptr;

    // 살아 있는 몬스터만 공격
    if (!Monster || !Monster->HasAuthority() || Monster->IsDead())
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    // 몽타주와 애니메이션 인스턴스 확인
    if (!AttackMontage || !Monster->GetMesh()
        || !Monster->GetMesh()->GetAnimInstance())
    {
        UE_LOG(LogTemp, Warning,
            TEXT("[MonsterAttack] Missing montage or AnimInstance: %s"),
            *GetNameSafe(Monster));

        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }
    
    // 공격마다 타격 여부 초기화
    bHitProcessed = false;

    if (!HitEventTag.IsValid() || !DamageEffectClass)
    {
        UE_LOG(LogTemp, Warning,
            TEXT("[MonsterAttack] Missing HitEventTag or DamageEffectClass"));

        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    // 비용과 쿨다운 확인
    if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    UAbilityTask_PlayMontageAndWait* MontageTask =
        UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
            this,
            FName(TEXT("MonsterAttackMontage")),
            AttackMontage.Get(),
            FMath::Max(0.1f, AttackPlayRate),
            NAME_None,
            true); // 능력 종료 시 몽타주도 정지

    if (!MontageTask)
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    MontageTask->OnCompleted.AddDynamic(
        this, &UWHMonsterMeleeAbility::OnAttackCompleted);

    MontageTask->OnInterrupted.AddDynamic(
        this, &UWHMonsterMeleeAbility::OnAttackInterrupted);

    MontageTask->OnCancelled.AddDynamic(
        this, &UWHMonsterMeleeAbility::OnAttackInterrupted);

    UE_LOG(LogTemp, Log,
        TEXT("[MonsterAttack] Montage requested: %s"),
        *GetNameSafe(Monster));

    // 몽타주 재생 전에 타격 이벤트부터 대기
    UAbilityTask_WaitGameplayEvent* HitTask =
        UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(
            this, HitEventTag, nullptr, true, true);

    if (!HitTask)
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    HitTask->EventReceived.AddDynamic(
        this, &UWHMonsterMeleeAbility::OnMeleeHitEvent);

    HitTask->ReadyForActivation();
    MontageTask->ReadyForActivation();
}

void UWHMonsterMeleeAbility::OnAttackCompleted()
{
    if (!IsActive())
    {
        return;
    }

    // 공격 정상 종료
    EndAbility(
        CurrentSpecHandle,
        CurrentActorInfo,
        CurrentActivationInfo,
        true,
        false);
}

void UWHMonsterMeleeAbility::OnAttackInterrupted()
{
    if (!IsActive())
    {
        return;
    }

    // 중단된 공격 종료
    EndAbility(
        CurrentSpecHandle,
        CurrentActorInfo,
        CurrentActivationInfo,
        true,
        true);
}

void UWHMonsterMeleeAbility::OnMeleeHitEvent(
    FGameplayEventData Payload)
{
    // 종료된 공격과 중복 타격 방지
    if (!IsActive() || bHitProcessed
        || Payload.EventTag != HitEventTag)
    {
        return;
    }

    AWHMonsterCharacterBase* Monster = CurrentActorInfo
        ? Cast<AWHMonsterCharacterBase>(
            CurrentActorInfo->AvatarActor.Get())
        : nullptr;

    if (!Monster || !Monster->HasAuthority()
        || Monster->IsDead() || !DamageEffectClass)
    {
        return;
    }

    UWorld* World = Monster->GetWorld();
    if (!World)
    {
        return;
    }

    // 빗나가도 이번 공격의 판정은 소모
    bHitProcessed = true;

    const FVector Start = Monster->GetActorLocation();
    const FVector End = Start
        + Monster->GetActorForwardVector()
        * FMath::Max(0.f, AttackRange);

    FCollisionQueryParams QueryParams;
    QueryParams.AddIgnoredActor(Monster);

    TArray<FHitResult> Hits;

    // 몬스터 전방을 구체로 검사
    World->SweepMultiByChannel(
        Hits,
        Start,
        End,
        FQuat::Identity,
        ECC_Pawn,
        FCollisionShape::MakeSphere(
            FMath::Max(1.f, AttackRadius)),
        QueryParams);

    UE_LOG(LogTemp, Log,
        TEXT("[MonsterAttack] Hit event: %s, Hits=%d"),
        *GetNameSafe(Monster), Hits.Num());

    TSet<AActor*> ProcessedActors;

    for (const FHitResult& Hit : Hits)
    {
        APawn* TargetPawn = Cast<APawn>(Hit.GetActor());

        // 현재는 플레이어만 공격 대상으로 처리
        if (!IsValid(TargetPawn)
            || !TargetPawn->IsPlayerControlled()
            || ProcessedActors.Contains(TargetPawn))
        {
            continue;
        }

        ProcessedActors.Add(TargetPawn);

        UAbilitySystemComponent* TargetASC =
            UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(
                TargetPawn);

        if (!TargetASC)
        {
            continue;
        }

        // 회피 무적과 사망 대상 제외
        const FGameplayTag DeadTag =
            FGameplayTag::RequestGameplayTag(
                TEXT("State.Debuff.Dead"));

        if (FWHCombatStatics::IsInvulnerable(TargetASC)
            || TargetASC->HasMatchingGameplayTag(DeadTag))
        {
            continue;
        }

        FGameplayEffectSpecHandle DamageSpec =
            MakeOutgoingGameplayEffectSpec(DamageEffectClass);

        if (!DamageSpec.IsValid())
        {
            continue;
        }

        DamageSpec.Data->AddDynamicAssetTag(
            FGameplayTag::RequestGameplayTag(
                TEXT("Combat.Damage.Melee")));

        // 이번 판정의 충돌 정보 전달
        DamageSpec.Data->GetContext().AddHitResult(Hit, true);

        TargetASC->ApplyGameplayEffectSpecToSelf(
            *DamageSpec.Data.Get());

        UE_LOG(LogTemp, Log,
            TEXT("[MonsterAttack] Damage GE applied: %s -> %s"),
            *GetNameSafe(Monster),
            *GetNameSafe(TargetPawn));
    }
}