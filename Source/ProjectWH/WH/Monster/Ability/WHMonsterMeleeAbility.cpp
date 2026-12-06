


#include "WHMonsterMeleeAbility.h"
#include "WH/Monster/Spitter/WHSpitterAnimationComponent.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Monster/Hitbox/WHMonsterWeaponHitbox.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "GameplayEffect.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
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
    
    AAIController* MonsterAI =
    Cast<AAIController>(Monster->GetController());

    UBlackboardComponent* AttackBlackboard = MonsterAI
    ? MonsterAI->GetBlackboardComponent()
    : nullptr;

    AActor* AttackTarget = AttackBlackboard
        ? Cast<AActor>(
            AttackBlackboard->GetValueAsObject(TEXT("TargetActor")))
        : nullptr;
    
    // 공격 시작 시 패턴을 한 번 선택
    if (!SelectAttackPattern(Monster, AttackTarget))
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    // 몽타주와 애니메이션 인스턴스 확인
    if (!ActiveAttackPattern.Montage || !Monster->GetMesh()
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
    bPatternLungeStarted = false;

    if ((!bUseWeaponHitbox && !HitEventTag.IsValid()) || !DamageEffectClass)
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
    
    if (bUseWeaponHitbox)
    {
        TInlineComponentArray<UWHMonsterWeaponHitbox*> Boxes(Monster);
        for (auto* Box : Boxes)
            if (Box->HitboxId == (ActiveAttackPattern.HitboxId.IsNone() ? AttackHitboxId : ActiveAttackPattern.HitboxId)
                || ActiveAttackPattern.AdditionalHitboxIds.Contains(Box->HitboxId))
            {
                Box->OnWeaponContact.AddUniqueDynamic(this, &ThisClass::OnWeaponHit);
                if (ActiveAttackPattern.PatternName == TEXT("LungeBite") && Box->HitboxId == TEXT("Bite"))
                    Box->OnWindowFinished.AddUObject(this, &ThisClass::OnBiteWindowFinished);
                Box->BeginAttack();
                ActiveHitboxes.Add(Box);
            }
        if (ActiveHitboxes.IsEmpty())
        {
            EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
            return;
        }
    }

    // 공격할 때는 방어 해제
    Monster->StopBlocking();

    UAbilityTask_PlayMontageAndWait* MontageTask =
        UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
        this,
        FName(TEXT("MonsterAttackMontage")),
        ActiveAttackPattern.Montage.Get(),
        FMath::Max(0.1f, ActiveAttackPattern.PlayRate),
        NAME_None,
        true);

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
        TEXT("[MonsterAttack] %s Pattern=%s Montage=%s"),
        *GetNameSafe(Monster),
        *ActiveAttackPattern.PatternName.ToString(),
        *GetNameSafe(ActiveAttackPattern.Montage.Get()));

    // 몽타주 재생 전에 타격 이벤트부터 대기
    UAbilityTask_WaitGameplayEvent* HitTask =
        bUseWeaponHitbox ? nullptr : UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(
            this, HitEventTag, nullptr, false, true);

    if (!bUseWeaponHitbox && !HitTask)
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    if (HitTask) HitTask->EventReceived.AddDynamic(
        this, &UWHMonsterMeleeAbility::OnMeleeHitEvent);

    UCharacterMovementComponent* Movement =
    Monster->GetCharacterMovement();

    if (!Movement)
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    // 기존 회전 설정 저장
    RotationLockedMonster = Monster;
    bSavedUseControllerRotationYaw =
        Monster->bUseControllerRotationYaw;
    bSavedUseControllerDesiredRotation =
        Movement->bUseControllerDesiredRotation;
    bSavedOrientRotationToMovement =
        Movement->bOrientRotationToMovement;

    bRotationLocked = true;

    // 공격 중 몸 방향 고정
    Monster->bUseControllerRotationYaw = false;
    Movement->bUseControllerDesiredRotation = false;
    Movement->bOrientRotationToMovement = false;
    
    // 공격 시작 방향과 대상 저장
    AttackStartYaw = Monster->GetActorRotation().Yaw;
    AttackTurnTarget.Reset();

    if (AAIController* AIController =
        Cast<AAIController>(Monster->GetController()))
    {
        if (UBlackboardComponent* Blackboard =
            AIController->GetBlackboardComponent())
        {
            AttackTurnTarget = Cast<AActor>(
                Blackboard->GetValueAsObject(TEXT("TargetActor")));
        }
    }

    UWorld* World = Monster->GetWorld();
    if (!World)
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    LastAttackTurnTime = World->GetTimeSeconds();

    // 공격 중에만 회전 갱신
    if (AttackTurnTarget.IsValid()
        && AttackTurnMaxAngle > 0.f
        && AttackTurnSpeed > 0.f)
    {
        World->GetTimerManager().SetTimer(
            AttackTurnTimerHandle,
            this,
            &UWHMonsterMeleeAbility::UpdateAttackRotation,
            0.016f,
            true);
    }

    // 골반이 최상위 본인 모션은 몸의 움직임을 자세에 유지
    // 자세에서 분리한 수평 이동량은 지정한 커브로 캐릭터 이동에 반영
    // 해당 커브가 없는 공격은 기존 동작 유지
    const UAnimMontage* TravelMontage = ActiveAttackPattern.Montage.Get();
    if (ActiveAttackPattern.LungeDistance <= 0.f && !TravelMontage->SlotAnimTracks.IsEmpty()
        && !TravelMontage->SlotAnimTracks[0].AnimTrack.AnimSegments.IsEmpty())
    {
        float SequenceTime = 0.f;
        const UAnimSequenceBase* Sequence =
            TravelMontage->SlotAnimTracks[0].AnimTrack.AnimSegments[0]
                .GetAnimationData(0.f, SequenceTime);
        const FName TravelCurve(TEXT("WH_MeleeTravelDistance"));
        if (Sequence && Sequence->HasCurveData(TravelCurve))
        {
            const float Distance = Sequence->EvaluateCurveData(
                TravelCurve, FAnimExtractContext(static_cast<double>(SequenceTime)));
            const float Duration = TravelMontage->GetPlayLength()
                / FMath::Max(0.1f, ActiveAttackPattern.PlayRate);
            if (FMath::IsFinite(Distance) && !FMath::IsNearlyZero(Distance)
                && Duration > KINDA_SMALL_NUMBER)
            {
                if (MonsterAI) { MonsterAI->StopMovement(); }
                UAbilityTask_ApplyRootMotionConstantForce* TravelTask =
                    UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(
                        this, TEXT("MeleeTravel"), Monster->GetActorForwardVector(),
                        Distance / Duration, Duration, false, nullptr,
                        ERootMotionFinishVelocityMode::SetVelocity, FVector::ZeroVector,
                        0.f, true);
                if (TravelTask) { TravelTask->ReadyForActivation(); }
            }
        }
    }

    // 재생 직전 기록해서 중단된 공격도 즉시 연속 사용하지 않게 한다.
    if (ActiveAttackPattern.PatternCooldown > 0.f)
        PatternLastStartTimes.Add(ActiveAttackPattern.PatternName, GetWorld()->GetTimeSeconds());

    if (HitTask) HitTask->ReadyForActivation();
    MontageTask->ReadyForActivation();
    if (IsActive() && ActiveAttackPattern.LungeDistance > 0.f)
    {
        const float Delay = ActiveAttackPattern.LungeStartTime / FMath::Max(0.1f, ActiveAttackPattern.PlayRate);
        if (Delay <= KINDA_SMALL_NUMBER) BeginPatternLunge();
        else GetWorld()->GetTimerManager().SetTimer(PatternLungeTimerHandle, this,
            &ThisClass::BeginPatternLunge, Delay, false);
    }
}

void UWHMonsterMeleeAbility::EndAbility(
    const FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo,
    const FGameplayAbilityActivationInfo ActivationInfo,
    bool bReplicateEndAbility,
    bool bWasCancelled)
{
    if (!IsEndAbilityValid(Handle, ActorInfo))
    {
        return;
    }

    // 종료가 보류되면 복원도 함께 보류
    if (ScopeLockCount > 0)
    {
        Super::EndAbility(
            Handle, ActorInfo, ActivationInfo,
            bReplicateEndAbility, bWasCancelled);
        return;
    }
    
    for (const auto& WeakBox : ActiveHitboxes)
        if (auto* Box = WeakBox.Get())
        {
            Box->OnWeaponContact.RemoveDynamic(this, &ThisClass::OnWeaponHit);
            Box->OnWindowFinished.RemoveAll(this);
            Box->EndAttack();
        }
    ActiveHitboxes.Reset();

    // 공격 종료 시 회전 갱신 중지
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(
            AttackTurnTimerHandle);
        World->GetTimerManager().ClearTimer(PatternLungeTimerHandle);
        World->GetTimerManager().ClearTimer(MissRecoveryTimer);
    }

    AttackTurnTarget.Reset();
    LastAttackTurnTime = 0.0;

    if (bRotationLocked)
    {
        bRotationLocked = false;

        // 공격 전 회전 설정 복원
        if (AWHMonsterCharacterBase* Monster =
            RotationLockedMonster.Get())
        {
            Monster->bUseControllerRotationYaw =
                bSavedUseControllerRotationYaw;

            if (UCharacterMovementComponent* Movement =
                Monster->GetCharacterMovement())
            {
                Movement->bUseControllerDesiredRotation =
                    bSavedUseControllerDesiredRotation;

                Movement->bOrientRotationToMovement =
                    bSavedOrientRotationToMovement;
            }
        }

        RotationLockedMonster.Reset();
    }

    Super::EndAbility(
        Handle, ActorInfo, ActivationInfo,
        bReplicateEndAbility, bWasCancelled);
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
    if (bUseWeaponHitbox || !IsActive() || Payload.EventTag != HitEventTag)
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

    const FVector Start = Monster->GetActorLocation();
    const FVector End = Start
        + Monster->GetActorForwardVector()
        * FMath::Max(0.f, ActiveAttackPattern.Range);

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
        FMath::Max(1.f, ActiveAttackPattern.Radius)),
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

        FWHCombatStatics::StampDamageRow(
            *DamageSpec.Data.Get(), DamageId, Monster);

        TargetASC->ApplyGameplayEffectSpecToSelf(
            *DamageSpec.Data.Get());

        UE_LOG(LogTemp, Log,
            TEXT("[MonsterAttack] Damage GE applied: %s -> %s"),
            *GetNameSafe(Monster),
            *GetNameSafe(TargetPawn));
    }
}

void UWHMonsterMeleeAbility::UpdateAttackRotation()
{
    if (bPatternLungeStarted) return;
    AWHMonsterCharacterBase* Monster =
        RotationLockedMonster.Get();
    AActor* Target = AttackTurnTarget.Get();
    UWorld* World = GetWorld();

    if (!World)
    {
        return;
    }

    if (!IsActive() || !bRotationLocked
        || !IsValid(Monster) || !IsValid(Target)
        || !Monster->HasAuthority() || Monster->IsDead())
    {
        World->GetTimerManager().ClearTimer(
            AttackTurnTimerHandle);
        return;
    }

    // 실제 경과 시간으로 회전량 계산
    const double CurrentTime = World->GetTimeSeconds();
    const float DeltaTime = static_cast<float>(
        FMath::Max(0.0, CurrentTime - LastAttackTurnTime));
    LastAttackTurnTime = CurrentTime;

    FVector ToTarget =
        Target->GetActorLocation() - Monster->GetActorLocation();
    ToTarget.Z = 0.f;

    if (ToTarget.IsNearlyZero())
    {
        return;
    }

    const float MaxAngle =
        FMath::Clamp(AttackTurnMaxAngle, 0.f, 180.f);

    const float TargetYaw = ToTarget.Rotation().Yaw;

    // 시작 방향을 기준으로 목표 각도 제한
    const float DesiredOffset = FMath::Clamp(
        FMath::FindDeltaAngleDegrees(AttackStartYaw, TargetYaw),
        -MaxAngle,
        MaxAngle);

    FRotator Rotation = Monster->GetActorRotation();

    const float CurrentOffset = FMath::Clamp(
        FMath::FindDeltaAngleDegrees(
            AttackStartYaw, static_cast<float>(Rotation.Yaw)),
        -MaxAngle,
        MaxAngle);

    // 회전 속도만큼만 목표 방향으로 이동
    const float MaxStep =
        FMath::Max(0.f, AttackTurnSpeed) * DeltaTime;

    const float NewOffset = CurrentOffset + FMath::Clamp(
        DesiredOffset - CurrentOffset,
        -MaxStep,
        MaxStep);

    Rotation.Yaw = FRotator::NormalizeAxis(
        AttackStartYaw + NewOffset);

    Monster->SetActorRotation(Rotation);
}

bool UWHMonsterMeleeAbility::CanStartMeleeAttackWithDistance(
    const AWHMonsterCharacterBase* Monster,
    const AActor* Target,
    float InStartDistance, float InMinDistance) const
{
    if (!IsValid(Monster) || Monster->IsDead()
        || !IsValid(Target) || Monster == Target)
    {
        return false;
    }

    UWorld* World = Monster->GetWorld();

    const ACharacter* TargetCharacter =
        Cast<ACharacter>(Target);

    if (!World || !TargetCharacter)
    {
        return false;
    }

    const UCapsuleComponent* MonsterCapsule =
        Monster->GetCapsuleComponent();

    const UCapsuleComponent* TargetCapsule =
        TargetCharacter->GetCapsuleComponent();

    if (!MonsterCapsule || !TargetCapsule)
    {
        return false;
    }

    const FVector MonsterLocation =
        MonsterCapsule->GetComponentLocation();

    const FVector TargetLocation =
        TargetCapsule->GetComponentLocation();

    // 캡슐 발밑 높이 비교
    const double MonsterFeetZ = MonsterLocation.Z
        - MonsterCapsule->GetScaledCapsuleHalfHeight();

    const double TargetFeetZ = TargetLocation.Z
        - TargetCapsule->GetScaledCapsuleHalfHeight();

    if (FMath::Abs(TargetFeetZ - MonsterFeetZ)
        > FMath::Max(0.f, AttackMaxHeightDifference))
    {
        return false;
    }

    // 패턴에서 지정한 중심 간 수평 거리 사용
    if (!FMath::IsFinite(InStartDistance))
    {
        return false;
    }

    // Spitter's BP exposes one range for both selecting an attack and aiming its stream.
    const auto* Spitter = Monster->FindComponentByClass<UWHSpitterAnimationComponent>();
    const double MaxDistance = Spitter
        ? FMath::Clamp(Spitter->Acid.MaxRange, 100.f, 3000.f)
        : FMath::Max(0.f, InStartDistance);

    const double DistanceSquared = FVector::DistSquared2D(MonsterLocation, TargetLocation);
    if (DistanceSquared < FMath::Square(InMinDistance) || DistanceSquared
        > FMath::Square(MaxDistance))
    {
        return false;
    }

    // 두 캐릭터 사이의 장애물 확인
    FCollisionQueryParams QueryParams;
    QueryParams.AddIgnoredActor(Monster);
    QueryParams.AddIgnoredActor(Target);

    const bool bBlocked = World->LineTraceTestByChannel(
        MonsterLocation,
        TargetLocation,
        ECC_Visibility,
        QueryParams);

    return !bBlocked;
}

bool UWHMonsterMeleeAbility::IsPatternReady(
    const AWHMonsterCharacterBase* Monster, const FWHMonsterMeleePattern& Pattern) const
{
    if (Pattern.MaxHealthRatio < 1.f)
    {
        const auto* ASC = Monster ? Monster->GetAbilitySystemComponent() : nullptr;
        const auto* Stats = ASC ? ASC->GetSet<UWHCharacterAttributeSet>() : nullptr;
        if (!Stats || Stats->GetMaxHealth() <= 0.f || Stats->GetHealth() > Stats->GetMaxHealth() * Pattern.MaxHealthRatio)
            return false;
    }
    if (Pattern.PatternCooldown <= 0.f) return true;
    if (!Monster || !Monster->GetWorld()) return false;

    // 기본 객체로 검사하더라도 해당 몬스터의 실제 사용 기록을 확인한다.
    const UWHMonsterMeleeAbility* Instance = this;
    if (HasAnyFlags(RF_ClassDefaultObject))
    {
        auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Monster);
        const FGameplayAbilitySpec* Spec = ASC ? ASC->FindAbilitySpecFromClass(GetClass()) : nullptr;
        Instance = Spec ? Cast<UWHMonsterMeleeAbility>(Spec->GetPrimaryInstance()) : nullptr;
    }
    if (!Instance) return true;
    const double* LastStart = Instance->PatternLastStartTimes.Find(Pattern.PatternName);
    return !LastStart || Monster->GetWorld()->GetTimeSeconds() - *LastStart >= Pattern.PatternCooldown;
}

bool UWHMonsterMeleeAbility::CanStartMeleeAttack(
    const AWHMonsterCharacterBase* Monster,
    const AActor* Target) const
{
    if (!AttackPatterns.IsEmpty())
    {
        // 가능한 패턴이 하나라도 있으면 공격 가능
        for (const FWHMonsterMeleePattern& Pattern : AttackPatterns)
        {
            if (Pattern.SelectionWeight > 0.f && IsValid(Pattern.Montage.Get())
                && IsPatternReady(Monster, Pattern)
                && CanStartMeleeAttackWithDistance(
                    Monster, Target, Pattern.StartDistance, Pattern.MinStartDistance))
            {
                return true;
            }
        }

        return false;
    }

    // 배열을 쓰지 않는 몬스터는 기존 거리 계산 유지
    const ACharacter* TargetCharacter =
        IsValid(Target) ? Cast<ACharacter>(Target) : nullptr;

    const UCapsuleComponent* TargetCapsule = TargetCharacter
        ? TargetCharacter->GetCapsuleComponent()
        : nullptr;

    if (!IsValid(AttackMontage.Get()) || !TargetCapsule)
    {
        return false;
    }

    const float LegacyStartDistance =
        FMath::Max(0.f, AttackRange)
        + FMath::Max(1.f, AttackRadius)
        + TargetCapsule->GetScaledCapsuleRadius();

    return CanStartMeleeAttackWithDistance(
        Monster, Target, LegacyStartDistance);
}

bool UWHMonsterMeleeAbility::SelectAttackPattern(
    const AWHMonsterCharacterBase* Monster,
    const AActor* Target)
{
    // 이전 공격의 설정 정리
    ActiveAttackPattern = FWHMonsterMeleePattern{};

    if (AttackPatterns.IsEmpty())
    {
        if (!CanStartMeleeAttack(Monster, Target))
        {
            return false;
        }

        // 기존 단일 공격을 이번 패턴으로 사용
        ActiveAttackPattern.PatternName = FName(TEXT("Default"));
        ActiveAttackPattern.Montage = AttackMontage;
        ActiveAttackPattern.PlayRate = AttackPlayRate;
        ActiveAttackPattern.Range = AttackRange;
        ActiveAttackPattern.Radius = AttackRadius;
        return true;
    }

    TArray<int32> Candidates;
    float TotalWeight = 0.f;

    for (int32 Index = 0; Index < AttackPatterns.Num(); ++Index)
    {
        const FWHMonsterMeleePattern& Pattern = AttackPatterns[Index];

        if (Pattern.SelectionWeight > 0.f && IsValid(Pattern.Montage.Get())
                && IsPatternReady(Monster, Pattern)
            && CanStartMeleeAttackWithDistance(
                Monster, Target, Pattern.StartDistance, Pattern.MinStartDistance))
        {
            Candidates.Add(Index);
            TotalWeight += Pattern.SelectionWeight;
        }
    }

    if (Candidates.IsEmpty())
    {
        return false;
    }

    // 유효한 후보만 정규화하므로 거리 밖 패턴이 뽑혀 공격이 실패하지 않는다.
    float Roll = FMath::FRand() * TotalWeight;
    int32 SelectedIndex = Candidates.Last();
    for (const int32 Index : Candidates)
    {
        Roll -= AttackPatterns[Index].SelectionWeight;
        if (Roll < 0.f)
        {
            SelectedIndex = Index;
            break;
        }
    }
    ActiveAttackPattern = AttackPatterns[SelectedIndex];
    return true;
}


void UWHMonsterMeleeAbility::OnWeaponHit(const FHitResult& Hit)
{
    auto* Monster = CurrentActorInfo ? Cast<AWHMonsterCharacterBase>(CurrentActorInfo->AvatarActor.Get()) : nullptr;
    auto* Target = Cast<APawn>(Hit.GetActor());
    if (!bUseWeaponHitbox || !IsActive() || !Monster || !Monster->HasAuthority() || Monster->IsDead()
        || !IsValid(Target) || !Target->IsPlayerControlled() || !DamageEffectClass) return;
    auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
    if (!ASC || FWHCombatStatics::IsInvulnerable(ASC)
        || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return;
    // 무기가 벽 너머까지 움직여도 벽 뒤의 플레이어에게 피해를 주지 않는다.
    FCollisionQueryParams Params(SCENE_QUERY_STAT(GoblinWeaponWall), false, Monster);
    Params.AddIgnoredActor(Target);
    if (GetWorld()->LineTraceTestByChannel(Monster->GetActorLocation(),Target->GetActorLocation(),ECC_Visibility,Params)) return;
    auto Spec = MakeOutgoingGameplayEffectSpec(DamageEffectClass);
    if (!Spec.IsValid()) return;
    Spec.Data->AddDynamicAssetTag(FGameplayTag::RequestGameplayTag(TEXT("Combat.Damage.Melee")));
    Spec.Data->GetContext().AddHitResult(Hit,true);
    // 기존 타격표와 전투 계산을 그대로 사용하고, 맞았는지를 결정하는 부분만 교체한다.
    FWHCombatStatics::StampDamageRow(*Spec.Data.Get(),DamageId,Monster);
    // Dodged damage still goes through the attribute set to trigger the player dodge feedback.
    static const FGameplayTag DodgingTag = FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"));
    bHitProcessed |= !ASC->HasMatchingGameplayTag(DodgingTag);
    ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
}

void UWHMonsterMeleeAbility::OnBiteWindowFinished()
{
    if (IsActive() && !bHitProcessed)
    {
        // Leave notify processing before stopping the montage that owns the window.
        MissRecoveryTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(
            this, &ThisClass::RecoverFromMissedBite);
    }
}

void UWHMonsterMeleeAbility::RecoverFromMissedBite()
{
    auto* ASC = GetAbilitySystemComponentFromActorInfo();
    if (!IsActive() || bHitProcessed || !ASC || ASC->GetAnimatingAbility() != this
        || ASC->GetCurrentMontage() != ActiveAttackPattern.Montage.Get()) return;

    ASC->CurrentMontageStop(0.12f);
    OnAttackCompleted();
}

void UWHMonsterMeleeAbility::BeginPatternLunge()
{
    auto* Monster = CurrentActorInfo ? Cast<AWHMonsterCharacterBase>(CurrentActorInfo->AvatarActor.Get()) : nullptr;
    if (!IsActive() || !Monster || Monster->IsDead() || !Monster->HasAuthority()) return;
    bPatternLungeStarted = true;
    if (auto* AI = Cast<AAIController>(Monster->GetController())) AI->StopMovement();
    const float Duration = FMath::Max(0.05f, ActiveAttackPattern.LungeDuration)
        / FMath::Max(0.1f, ActiveAttackPattern.PlayRate);
    // 순간이동하지 않고 이동 컴포넌트로 전진하므로 벽과 플레이어 캡슐을 통과하지 않는다.
    // 능력이 취소되면 이 태스크도 함께 종료되어 전진 힘이 남지 않는다.
    auto* Task = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(
        this, TEXT("PatternLunge"), Monster->GetActorForwardVector(),
        FMath::Max(0.f, ActiveAttackPattern.LungeDistance) / Duration, Duration,
        false, nullptr, ERootMotionFinishVelocityMode::SetVelocity, FVector::ZeroVector, 0.f, true);
    if (Task) Task->ReadyForActivation();
}
