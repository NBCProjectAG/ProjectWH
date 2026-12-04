#include "WHChampionChargeAbility.h"
#include "WH/Monster/Audio/WHMonsterAudioComponent.h"
#include "WH/Monster/Boss/Shared/WHBossFallingRock.h"
#include "WH/Monster/Boss/Champion/WHChampionPatternDistance.h"
#include "WHChampionChargeRootMotion.h"
#include "WHChampionChargeSteering.h"
#include "WHChampionStompWarning.h"
#include "WH/Monster/Boss/Champion/WHChampionCombatComponent.h"
#include "WH/Monster/Boss/Champion/WHChampionCarryComponent.h"
#include "WH/Combat/WHDamageTypes.h"
#include "WH/Combat/WHCombatSettings.h"
#include "WH/Combat/WHProjectile.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "AbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Curves/CurveFloat.h"
#include "WH/Monster/Hitbox/WHMonsterWeaponHitbox.h"
#include "WH/Combat/WHCombatStatics.h"
#include "AbilitySystemGlobals.h"
#include "GameplayEffect.h"
#include "Animation/AnimSequence.h"
#include "EngineUtils.h"
#include "WH/PCG/Environment/Rockfall/WHAttackBreakable.h"

UWHChampionChargeAbility::UWHChampionChargeAbility()
{
    InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
    const auto AttackTag = FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"));
    ActivationOwnedTags.AddTag(AttackTag);
    ActivationBlockedTags.AddTag(AttackTag);
    ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")));
    ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Staggered")));
    const FString Folder = TEXT("/Game/WH/Monster/BP/Anima/Champion/Charge/");
    RoarMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(Folder + TEXT("AM_Champion_Roar.AM_Champion_Roar")));
    StartMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(Folder + TEXT("AM_Champion_ChargeStart.AM_Champion_ChargeStart")));
    LoopMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(Folder + TEXT("AM_Champion_ChargeLoop.AM_Champion_ChargeLoop")));
    RecoverMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(Folder + TEXT("AM_Champion_ChargeRecover.AM_Champion_ChargeRecover")));
    ChargeDamageEffect = TSoftClassPtr<UGameplayEffect>(FSoftObjectPath(TEXT("/Game/WH/AbilitySystem/GE_WHBasicDamage.GE_WHBasicDamage_C")));
}

void UWHChampionChargeAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
    const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
    Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
    Monster = ActorInfo ? Cast<AWHMonsterCharacterBase>(ActorInfo->AvatarActor.Get()) : nullptr;
    auto* M = Monster.Get();
    auto* KickSettings = M ? M->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
    const bool bFromKick = KickSettings && (KickSettings->bKickChargeRequested || KickSettings->bHazardChargeRequested);
    bJumpFollowup = KickSettings && KickSettings->bJumpChargeRequested;
    bHoldingJumpPreparation = false; JumpTargetFreeSince = -1.;
    JumpLaunchNotBefore = bJumpFollowup ? KickSettings->JumpLandedAt
        + FMath::Max(0.f,KickSettings->JumpShockwaveTravelTime)
        + FMath::Max(0.f,KickSettings->JumpShockwaveStaggerTime)
        + FMath::Max(0.f,KickSettings->JumpFollowupDodgeGrace) : 0.;
    if (KickSettings)
    {
        KickSettings->bKickChargeRequested = false;
        KickSettings->bHazardChargeRequested = false;
    }
    auto* AI = M ? Cast<AAIController>(M->GetController()) : nullptr;
    Target = AI && AI->GetBlackboardComponent() ? Cast<AActor>(AI->GetBlackboardComponent()->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
    if (!M || !M->HasAuthority() || M->IsDead() || !Target.IsValid() || !M->GetMesh()->GetAnimInstance()
        || !RoarMontage.LoadSynchronous() || !StartMontage.LoadSynchronous() || !LoopMontage.LoadSynchronous()
        || !RecoverMontage.LoadSynchronous() || !ChargeDamageEffect.LoadSynchronous()
        || !CommitAbility(Handle, ActorInfo, ActivationInfo))
    {
        CancelCharge();
        return;
    }
    AI->StopMovement();
    M->StopBlocking();
    auto* Movement = M->GetCharacterMovement();
    Movement->StopMovementImmediately();
    bSavedControllerYaw = M->bUseControllerRotationYaw;
    bSavedDesiredRotation = Movement->bUseControllerDesiredRotation;
    bSavedOrientMovement = Movement->bOrientRotationToMovement;
    bRotationSaved = true;
    M->bUseControllerRotationYaw = false;
    Movement->bUseControllerDesiredRotation = false;
    Movement->bOrientRotationToMovement = false;
    Stage = bFromKick ? EStage::Prepare : EStage::Roar;
    StompTransitionAt = StompImpactAt = 0.;
    ChargeHitActors.Reset();
    bChargeHitPlayer = false;
    bPendingWallHit = false;
    if (auto* Settings = M->FindComponentByClass<UWHChampionCombatComponent>())
        Settings->LastChargeResult = EWHChampionChargeResult::None;
    LastUpdateAt = GetWorld()->GetTimeSeconds();
    GetWorld()->GetTimerManager().SetTimer(UpdateTimer, this, &ThisClass::UpdateCharge, .016f, true);
    if (!PlayStage(bFromKick ? StartMontage.Get() : RoarMontage.Get())) CancelCharge();
}

bool UWHChampionChargeAbility::PlayStage(UAnimMontage* Montage, float Rate)
{
    StopStageTask();
    if (!Montage) return false;
    ActiveMontage = Montage;
    StageDeadline = GetWorld()->GetTimeSeconds() + Montage->GetPlayLength()
        / (FMath::Max(.1f, Rate) * FMath::Max(.01f, Montage->RateScale)) + 1.;
    MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, NAME_None, Montage,
        FMath::Max(.1f, Rate), NAME_None, true);
    if (!MontageTask) return false;
    MontageTask->OnCompleted.AddDynamic(this, &ThisClass::OnStageFinished);
    // 포효와 준비는 자세가 완전히 풀리기 전에 다음 모션을 겹쳐 재생
    // 완료만 기다리면 기본 자세로 돌아갔다가 다시 숙이는 구간이 생김
    // 벽 충돌 회복은 끝까지 재생하고, 돌진 시간은 이동 갱신에서 관리
    const auto* FollowupSettings = Monster.IsValid() ? Monster->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
    // 발구르기 연계는 회복이 Idle로 완전히 풀리기 전에 겹쳐서 시작
    const bool bBlendIntoStomp = Stage == EStage::Recover && FollowupSettings
        && FollowupSettings->LastChargeResult == EWHChampionChargeResult::TimedOut && !FollowupSettings->ChargeFollowupAbilityClass;
    if (Stage == EStage::Roar || Stage == EStage::Prepare || bBlendIntoStomp)
        MontageTask->OnBlendOut.AddDynamic(this, &ThisClass::OnStageFinished);
    MontageTask->OnInterrupted.AddDynamic(this, &ThisClass::CancelCharge);
    MontageTask->OnCancelled.AddDynamic(this, &ThisClass::CancelCharge);
    UE_LOG(LogTemp, Log, TEXT("[ChampionCharge] Stage=%d Montage=%s"), static_cast<int32>(Stage), *GetNameSafe(Montage));
    MontageTask->ReadyForActivation();
    return IsActive();
}

void UWHChampionChargeAbility::StopStageTask()
{
    if (MontageTask)
    {
        // 다음 단계로 넘어갈 때 중단 알림 때문에 능력 전체가 취소되지 않게 먼저 해제
        MontageTask->OnCompleted.RemoveAll(this);
        MontageTask->OnBlendOut.RemoveAll(this);
        MontageTask->OnInterrupted.RemoveAll(this);
        MontageTask->OnCancelled.RemoveAll(this);
        MontageTask->EndTask();
        MontageTask = nullptr;
    }
}

void UWHChampionChargeAbility::OnStageFinished()
{
    if (!IsActive()) return;
    if (Stage == EStage::Roar)
    {
        Stage = EStage::Prepare;
        if (!PlayStage(StartMontage.Get())) CancelCharge();
    }
    else if (Stage == EStage::Prepare)
    {
        if (bJumpFollowup && !CanLaunchJumpFollowup())
        {
            // 준비가 끝났어도 곧바로 달려들지 않음. 완성된 돌진 자세를 유지하며 해제 시점을 기다림
            bHoldingJumpPreparation = true;
            if (!PlayStage(LoopMontage.Get())) { CancelCharge(); return; }
            GetAbilitySystemComponentFromActorInfo()->CurrentMontageSetPlayRate(0.f);
        }
        else StartCharge();
    }
    else if (Stage == EStage::Charge) FinishChargeMovement();
    else if (Stage == EStage::Recover)
    {
        auto* Settings = Monster.IsValid() ? Monster->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
        if (Settings && Settings->LastChargeResult == EWHChampionChargeResult::TimedOut && !Settings->ChargeFollowupAbilityClass)
            StartStomp();
        else EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
    }
    else if (Stage != EStage::Fall && Stage != EStage::Down)
        EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UWHChampionChargeAbility::StartCharge()
{
    if (!Monster.IsValid()) { CancelCharge(); return; }
    auto* Mesh = Monster->GetMesh();
    if (!Mesh || ChargeHitboxBone.IsNone() || !Mesh->DoesSocketExist(ChargeHitboxBone))
    {
        UE_LOG(LogTemp, Warning, TEXT("[ChampionCharge] Missing hitbox bone/socket: %s"), *ChargeHitboxBone.ToString());
        CancelCharge();
        return;
    }
    bHoldingJumpPreparation = false;
    bPendingWallHit = false;
    ChargeProgressLocation = Monster->GetActorLocation();
    ChargeProgressAt = GetWorld()->GetTimeSeconds();
    Monster->GetCapsuleComponent()->OnComponentHit.AddUniqueDynamic(this, &ThisClass::OnChargeCapsuleHit);
    Stage = EStage::Charge;
    if (auto* ASC = GetAbilitySystemComponentFromActorInfo())
    {
        auto Filter = FGameplayEffectApplicationQuery::CreateLambda(
            [](const FActiveGameplayEffectsContainer&, const FGameplayEffectSpec& Spec)
            {
                const UClass* StaggerClass = GetDefault<UWHCombatSettings>()->StaggerEffect.Get();
                return !StaggerClass || !Spec.Def || !Spec.Def->IsA(StaggerClass);
            });
        ChargeStaggerFilter = Filter.GetHandle();
        ASC->GameplayEffectApplicationQueries.Add(MoveTemp(Filter));
    }
    bChargeDirectionLocked = false;
    if (!PlayStage(LoopMontage.Get(), ChargePlayRate)) { CancelCharge(); return; }
    // 공용 상자를 왼팔 본에 부착. 캡슐 위치가 아니라 실제 팔의 궤적을 따라 판정
    ChargeHitbox = NewObject<UWHMonsterWeaponHitbox>(Monster.Get());
    ChargeHitbox->HitboxId = TEXT("ChargeArm");
    ChargeHitbox->bDrawHitbox = bDrawChargeHitbox;
    ChargeHitbox->SetupAttachment(Mesh, ChargeHitboxBone);
    ChargeHitbox->SetRelativeLocation(ChargeHitboxOffset);
    ChargeHitbox->SetRelativeRotation(ChargeHitboxRotation);
    ChargeHitbox->SetBoxExtent(ChargeHitboxExtent.ComponentMax(FVector(1.f)));
    ChargeHitbox->RegisterComponent();
    ChargeHitbox->OnWeaponContact.AddUniqueDynamic(this, &ThisClass::ApplyChargeHit);
    ChargeHitbox->BeginAttack();
    ChargeHitbox->OpenWindow();
    // 원본 루트 이동은 추출만 하고 캡슐 이동에는 중복 적용하지 않음
    // 애니메이션 파일은 그대로 두고 이 돌진 동안에만 루트 모션 소스로 이동
    if (auto* Anim = Monster->GetMesh()->GetAnimInstance())
    {
        SavedRootMotionMode = static_cast<uint8>(Anim->RootMotionMode.GetValue());
        bRootMotionModeSaved = true;
        Anim->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
    }
    // 짧은 돌진 모션은 반복하고 실제 돌진 시간은 따로 관리
    const FName Section = LoopMontage.Get()->GetSectionName(0);
    if (!Section.IsNone()) GetAbilitySystemComponentFromActorInfo()->CurrentMontageSetNextSectionName(Section, Section);
    ChargeStartedAt = GetWorld()->GetTimeSeconds();
    LastUpdateAt = ChargeStartedAt;
    auto ChargeMotion = MakeShared<FWHChampionChargeRootMotion>();
    ChargeMotion->InstanceName = TEXT("ChampionChargeMove");
    ChargeMotion->AccumulateMode = ERootMotionAccumulateMode::Override;
    ChargeMotion->Priority = 5;
    ChargeMotion->bInLocalSpace = true;
    ChargeMotion->Force = FVector::ForwardVector * FMath::Max(1.f, ChargeSpeed);
    ChargeMotion->Duration = FMath::Max(.1f, ChargeDuration);
    ChargeMotion->AccelerationTime = FMath::Max(0.f, ChargeAccelerationTime);
    ChargeMotion->MaxSpeedMultiplier = FMath::Max(1.f, ChargeMaxSpeedMultiplier);
    ChargeMotion->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
    // 종료 직전 속도를 유지해서 회복 동작의 감속으로 이어줌
    ChargeMotion->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::MaintainLastRootMotionVelocity;
    ChargeRootMotionId = Monster->GetCharacterMovement()->ApplyRootMotionSource(ChargeMotion);
    if (!ChargeRootMotionId) CancelCharge();
}

void UWHChampionChargeAbility::UpdateCharge()
{
    auto* M = Monster.Get();
    if (!IsActive() || !M || M->IsDead()) { CancelCharge(); return; }
    if ((Stage == EStage::Roar || Stage == EStage::Prepare || Stage == EStage::Charge) && !Target.IsValid()) { CancelCharge(); return; }
    const double Now = GetWorld()->GetTimeSeconds();
    const float Dt = FMath::Clamp(static_cast<float>(Now - LastUpdateAt), 0.f, .1f);
    if (IsResolvingWallFall())
        if (auto* Settings = M->FindComponentByClass<UWHChampionCombatComponent>())
            Settings->NextApproachTime += FMath::Max(0., Now - LastUpdateAt);
    LastUpdateAt = Now;
    auto* Settings = M->FindComponentByClass<UWHChampionCombatComponent>();
    // 회복·기상 완료 알림이 누락돼도 AI의 행동 잠금이 계속 남지 않게 정리
    if ((Stage == EStage::Recover || Stage == EStage::GetUp || Stage == EStage::Stomp)
        && Now > StageDeadline)
    { CancelCharge(); return; }
    if (Stage == EStage::Prepare && bJumpFollowup)
    {
        const bool bCanLaunch = CanLaunchJumpFollowup();
        if (bHoldingJumpPreparation && bCanLaunch) { StartCharge(); return; }
    }
    // 회복의 끝까지 기다리지 않고 제동 자세에서 발을 드는 동작으로 바로 연결
    if (Stage == EStage::Recover && StompTransitionAt > 0. && Now >= StompTransitionAt)
        StartStomp();
    if (!IsActive()) return;
    if (Stage == EStage::Stomp && Settings && !bStompHitProcessed
        && Now - EndStageStartedAt >= StompHitDelay)
    {
        bStompHitProcessed = true;
        if (StompWarning) { StompWarning->Destroy(); StompWarning = nullptr; }
        ApplyStompDamage();
        // 내려찍은 뒤 자세를 추스르는 부분은 원래 속도로 유지
        if (auto* Anim = M->GetMesh()->GetAnimInstance()) Anim->Montage_SetPlayRate(ActiveMontage, 1.f);
    }
    if (Stage == EStage::Fall && Now - EndStageStartedAt >= FallDuration)
    {
        Stage = EStage::Down;
        EndStageStartedAt = Now;
    }
    if (Stage == EStage::Down && Now - EndStageStartedAt >= (Settings ? FMath::Max(0.f, Settings->ChargeKnockdownDuration) : 3.f))
    {
        Stage = EStage::GetUp;
        if (!Settings || !PlaySequence(Settings->ChargeGetUpAnimation.LoadSynchronous()))
        {
            // 기상 에셋 미지정 시 영구 정지하지 않도록 Idle 복귀. 기상 모션 제작 후 교체할 자리
            EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
        }
        return;
    }
    const auto* FollowupSettings = Monster.IsValid() ? Monster->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
    // 발구르기 연계는 회복이 Idle로 완전히 풀리기 전에 겹쳐서 시작
    const bool bBlendIntoStomp = Stage == EStage::Recover && FollowupSettings
        && FollowupSettings->LastChargeResult == EWHChampionChargeResult::TimedOut && !FollowupSettings->ChargeFollowupAbilityClass;
    if (Stage == EStage::Roar || Stage == EStage::Prepare || bBlendIntoStomp)
    {
        const float Wanted = (Target->GetActorLocation() - M->GetActorLocation()).Rotation().Yaw;
        float TurnSpeed = FMath::Max(0.f, PreparationTurnSpeed);
        if (Stage == EStage::Prepare && ActiveMontage && !bHoldingJumpPreparation)
        {
            // 슬램·발차기 연계는 포효 없이 짧은 준비만 재생하므로 기존 90도/초로는 뒤쪽 상대를 못 봄
            // 블렌드 아웃 전에 남은 각도를 소화하도록 회전 속도를 보정. 순간 회전은 하지 않음
            if (const auto* Anim = M->GetMesh()->GetAnimInstance())
            {
                const float Rate = FMath::Max(.1f, FMath::Abs(Anim->Montage_GetPlayRate(ActiveMontage)));
                const float BlendTrigger = ActiveMontage->BlendOutTriggerTime >= 0.f
                    ? ActiveMontage->BlendOutTriggerTime : ActiveMontage->BlendOut.GetBlendTime();
                const float Remaining = FMath::Max(.016f,
                    (ActiveMontage->GetPlayLength() - Anim->Montage_GetPosition(ActiveMontage) - BlendTrigger) / Rate - .05f);
                const float Angle = FMath::Abs(FMath::FindDeltaAngleDegrees(M->GetActorRotation().Yaw, Wanted));
                TurnSpeed = FMath::Max(TurnSpeed, FMath::Min(540.f, Angle / Remaining));
            }
        }
        const float Yaw = FMath::FixedTurn(M->GetActorRotation().Yaw, Wanted, TurnSpeed * Dt);
        M->SetActorRotation(FRotator(0.f, Yaw, 0.f));
    }
    else if (Stage == EStage::Charge)
    {
        const float Elapsed = static_cast<float>(Now - ChargeStartedAt);
        // 같은 프레임에 시간이 끝나더라도 실제 벽 충돌을 먼저 처리
        if (bPendingWallHit)
        {
            const FHitResult Hit = PendingWallHit;
            bPendingWallHit = false;
            BeginRecovery(true, &Hit);
            return;
        }
        if (Elapsed >= FMath::Max(.1f, ChargeDuration))
        {
            FinishChargeMovement();
            return;
        }
        const float CurrentSpeed = FMath::Max(1.f, ChargeSpeed) * FWHChampionChargeRootMotion::SpeedMultiplierAt(
            Elapsed, ChargeAccelerationTime, ChargeMaxSpeedMultiplier);
        const FVector ToTarget = Target->GetActorLocation() - M->GetActorLocation();
        const auto* TargetCharacter = Cast<ACharacter>(Target.Get());
        const float TargetRadius = TargetCharacter ? TargetCharacter->GetCapsuleComponent()->GetScaledCapsuleRadius() : 0.f;
        // 중심 사이 거리에서 두 캡슐 반경을 빼서 접촉까지 남은 수평 거리로 판단
        const float Gap = FMath::Max(0.f, ToTarget.Size2D() - M->GetCapsuleComponent()->GetScaledCapsuleRadius() - TargetRadius);
        const float AccelerationAlpha = ChargeMaxSpeedMultiplier > 1.f
            ? (ChargeAccelerationTime > KINDA_SMALL_NUMBER ? FMath::Clamp(Elapsed / ChargeAccelerationTime, 0.f, 1.f) : 1.f) : 0.f;
        const float Yaw = WHChampionChargeSteering::UpdateYaw(bChargeDirectionLocked, M->GetActorRotation().Yaw,
            ToTarget, Gap, CurrentSpeed, AccelerationAlpha, ChargeInitialTurnSpeed, ChargeTurnSpeed,
            ChargeDirectionLockTime, Dt, CarryComponent && CarryComponent->GetCarriedCharacter());
        M->SetActorRotation(FRotator(0.f, Yaw, 0.f));
        // 실제로 막힌 장애물에만 파괴 요청. 성공 여부에 따라 회복 또는 넘어짐 선택
        // 이동 캡슐과 같은 충돌 응답을 사용하므로 벽이나 플레이어를 뚫고 이동하지 않음
        auto* Capsule = M->GetCapsuleComponent();
        FCollisionQueryParams Query(SCENE_QUERY_STAT(ChampionChargeObstacle), false, M);
        if (CarryComponent && CarryComponent->GetCarriedCharacter())
            Query.AddIgnoredActor(CarryComponent->GetCarriedCharacter());
        const FVector Start = M->GetActorLocation();
        TArray<FHitResult> Hits;
        GetWorld()->SweepMultiByChannel(Hits, Start, Start + M->GetActorForwardVector() * FMath::Max(15.f, CurrentSpeed * Dt),
            FQuat::Identity, Capsule->GetCollisionObjectType(),
            FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(),
                FMath::Max(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight() - 1.f)), Query,
            FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()));
        for (const FHitResult& Hit : Hits)
        {
            if (IsChargeWall(Hit)) { BeginRecovery(true, &Hit); return; }
        }
        // 기둥 모서리에 걸려 이동하지 못해도 돌진 루프 전체를 기다리지 않음
        // 벽을 확인하지 못한 정체는 넘어짐으로 꾸미지 않고 제자리 회복으로 종료
        if (FVector::Dist2D(Start, ChargeProgressLocation) >= 5.f)
        { ChargeProgressLocation = Start; ChargeProgressAt = Now; }
        if (Now - ChargeProgressAt >= .3)
        { BeginRecovery(true); return; }
        if (WHChampionPatternDistance::ShouldEndMiss(Elapsed,
            FVector::DotProduct(ToTarget, M->GetActorForwardVector()), bChargeHitPlayer,
            CarryComponent && CarryComponent->GetCarriedCharacter()))
        {
            // 벽 충돌부터 확인한 뒤 빗나감 종료. 발구르기 없이 기존 제동·회복으로 연결.
            UE_LOG(LogTemp, Log, TEXT("[ChampionCharge] Miss passed target; braking at %.2fs"), Elapsed);
            FinishChargeMovement();
        }
    }
}

bool UWHChampionChargeAbility::IsChargeWall(const FHitResult& Hit) const
{
    const auto* M = Monster.Get();
    // 바닥과 캐릭터는 벽 충돌이 아님. 처음부터 기둥과 겹친 관통 결과도 놓치지 않음
    const UPrimitiveComponent* Component = Hit.GetComponent();
    const AActor* Actor = Hit.GetActor();
    return M && Hit.bBlockingHit && Component && !Cast<APawn>(Actor)
        && Component->GetCollisionObjectType() != ECC_GameTraceChannel1 // Projectile
        && !Cast<AWHProjectile>(Actor)
        && !(Actor && Actor->FindComponentByClass<UProjectileMovementComponent>())
        && (Hit.bStartPenetrating ? Hit.Normal.Z < .5f : !M->GetCharacterMovement()->IsWalkable(Hit));
}

void UWHChampionChargeAbility::OnChargeCapsuleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor,
    UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
    if (IsActive() && Stage == EStage::Charge && !bPendingWallHit && IsChargeWall(Hit))
    { PendingWallHit = Hit; bPendingWallHit = true; }
}

void UWHChampionChargeAbility::FinishChargeMovement()
{
    BeginRecovery(false);
}

void UWHChampionChargeAbility::BeginRecovery(bool bBlocked, const FHitResult* WallHit)
{
    if (!IsActive() || Stage != EStage::Charge) return;
    const float RecoverySpeed = Monster.IsValid() ? Monster->GetVelocity().Size2D() : 0.f;
    // 피해 처리 중 다른 콜백이 와도 충돌 피해가 중복되지 않도록 먼저 단계 전환
    RemoveChargeStaggerFilter();
    Stage = EStage::Recover;
    auto* Settings = Monster.IsValid() ? Monster->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
    const bool bWall = bBlocked && WallHit && IsChargeWall(*WallHit);
    // 충돌 당시 붙잡고 있었는지를 피해 전에 기억. 벽 피해로 대상이 죽어 해제돼도 넘어짐으로 바뀌면 안 됨
    const bool bWasCarrying = CarryComponent && CarryComponent->GetCarriedCharacter();
    bool bBroken = false;
    if (bWall)
    {
        // 오브젝트가 가진 공통 파괴 규칙을 존중. 파괴 거절 시 단단한 벽으로 처리
        // 강제 Destroy는 하지 않으며, 붙잡은 대상이 없어도 벽 파괴는 요청
        if (auto* Breakable = Cast<IWHAttackBreakable>(WallHit->GetActor()))
            bBroken = Breakable->NotifyAttackHit(Monster.Get(), WallHit->ImpactPoint, Monster->GetActorForwardVector());
        if (IsActive()) ApplyWallImpactDamage(*WallHit);
    }
    if (Settings) Settings->LastChargeResult = bWall
        ? (bBroken ? EWHChampionChargeResult::BrokenWall : EWHChampionChargeResult::SolidWall)
        : (bBlocked ? EWHChampionChargeResult::Interrupted
            : (bChargeHitPlayer ? EWHChampionChargeResult::TimedOut : EWHChampionChargeResult::Missed));
    // 피해 이벤트가 능력을 취소한 경우 EndAbility에서 이미 붙잡기와 이동을 정리함
    if (!IsActive()) return;
    // 잡은 대상을 놓은 뒤에는 감속 이동으로 다시 밀지 않도록 즉시 정지
    ReleaseCarriedPlayer();
    bBlocked |= bWasCarrying;
    CloseChargeHitbox();
    StopChargeRootMotion();
    if (MovementTask)
    {
        MovementTask->OnFinish.RemoveAll(this);
        MovementTask->EndTask();
        MovementTask = nullptr;
    }
    if (!Monster.IsValid()) { CancelCharge(); return; }
    // 단단한 벽에 혼자 박았을 때만 넘어짐. 플레이어를 잡고 박았으면 추가 피해 후 회복
    if (bWall && !bBroken && !bWasCarrying)
    {
        Monster->GetCharacterMovement()->StopMovementImmediately();
        Stage = EStage::Fall;
        UWHMonsterAudioComponent::Emit(Monster.Get(),TEXT("WallStun"),Monster->GetActorLocation());
        EndStageStartedAt = GetWorld()->GetTimeSeconds();
        auto* Fall = Settings ? Settings->ChargeWallFallAnimation.LoadSynchronous() : nullptr;
        FallDuration = Fall ? Fall->GetPlayLength() : 0.;
        if (!PlaySequence(Fall, true))
        {
            UE_LOG(LogTemp, Warning, TEXT("[ChampionCharge] Missing wall fall animation"));
            CancelCharge();
        }
        return;
    }
    // 적중 후 시간 종료된 경우에만 발구르기 연계. 빗나가면 경고 원 없이 회복만 재생
    const bool bFollowStomp = Settings && Settings->LastChargeResult == EWHChampionChargeResult::TimedOut
        && !Settings->ChargeFollowupAbilityClass;
    const float RecoveryRate = bFollowStomp ? 1.3f : 1.f;
    // 짧아진 준비 중에도 보스가 계속 미끄러지지 않도록 제동 역시 전환 전에 끝냄
    const float BrakeDuration = bFollowStomp ? FMath::Min(RecoveryBrakeDuration, .18f) : RecoveryBrakeDuration;
    if (bFollowStomp)
    {
        const double ReleasedAt = GetWorld()->GetTimeSeconds();
        StompTransitionAt = ReleasedAt + .18;
        StompImpactAt = ReleasedAt + .9;
        // 제동 곡선 (1-t)^2의 이동량까지 반영해 멈춰 설 바닥에 먼저 경고
        // 붙잡았다 놓는 경우는 즉시 정지하므로 추가 이동량 없음
        const FVector Offset = !bBlocked && BrakeDuration > KINDA_SMALL_NUMBER
            ? Monster->GetActorForwardVector() * RecoverySpeed * FMath::Clamp(BrakeDuration, .01f, .8f) / 3.f
            : FVector::ZeroVector;
        PrepareStompWarning(.9f, Offset);
    }
    if (!PlayStage(RecoverMontage.Get(), RecoveryRate)) { CancelCharge(); return; }
    if (!bBlocked && BrakeDuration > KINDA_SMALL_NUMBER)
    {
        // 처음에는 돌진 속도를 이어받고 빠르게 줄여, 발이 지면을 잡은 뒤에는 밀리지 않게 함
        BrakeStrengthCurve = NewObject<UCurveFloat>(this);
        for (int32 Index = 0; Index <= 16; ++Index)
        {
            const float T = Index / 16.f;
            BrakeStrengthCurve->FloatCurve.AddKey(T, FMath::Square(1.f - T));
        }
        MovementTask = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(this, TEXT("ChampionRecoveryBrake"),
            Monster->GetActorForwardVector(), RecoverySpeed, FMath::Clamp(BrakeDuration, .01f, .8f),
            false, BrakeStrengthCurve, ERootMotionFinishVelocityMode::SetVelocity, FVector::ZeroVector, 0.f, true);
        if (!MovementTask) { CancelCharge(); return; }
        MovementTask->ReadyForActivation();
    }
    else
    {
        Monster->GetCharacterMovement()->StopMovementImmediately();
        RestoreRootMotionMode();
    }
}

void UWHChampionChargeAbility::RestoreRootMotionMode()
{
    if (bRootMotionModeSaved && Monster.IsValid())
        if (auto* Anim = Monster->GetMesh()->GetAnimInstance())
            Anim->SetRootMotionMode(static_cast<ERootMotionMode::Type>(SavedRootMotionMode));
    bRootMotionModeSaved = false;
}

void UWHChampionChargeAbility::StopChargeRootMotion()
{
    if (Monster.IsValid()) Monster->GetCapsuleComponent()->OnComponentHit.RemoveAll(this);
    bPendingWallHit = false;
    if (ChargeRootMotionId && Monster.IsValid())
        Monster->GetCharacterMovement()->RemoveRootMotionSourceByID(ChargeRootMotionId);
    ChargeRootMotionId = 0;
}

void UWHChampionChargeAbility::ApplyChargeHit(const FHitResult& Hit)
{
    auto* M = Monster.Get();
    auto* Pawn = Cast<APawn>(Hit.GetActor());
    if (!IsActive() || Stage != EStage::Charge || !M || !M->HasAuthority() || M->IsDead()
        || !IsValid(Pawn) || !Pawn->IsPlayerControlled() || ChargeHitActors.Contains(Pawn)) return;
    auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);
    if (!ASC) return;
    // 벽 너머의 겹침은 제외. 기존 근접 공격과 같은 무적·사망 규칙을 적용
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ChampionChargeDamage), false, M);
    Query.AddIgnoredActor(Pawn);
    if (GetWorld()->LineTraceTestByChannel(M->GetActorLocation(), Pawn->GetActorLocation(), ECC_Visibility, Query)) return;
    ChargeHitActors.Add(Pawn);
    if (FWHCombatStatics::IsInvulnerable(ASC)
        || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return;
    auto Spec = MakeOutgoingGameplayEffectSpec(ChargeDamageEffect.Get());
    if (!Spec.IsValid()) return;
    // 단순 겹침이나 회피 무적은 적중으로 세지 않음. 빗나간 돌진에는 발구르기를 붙이지 않음
    bChargeHitPlayer = true;
    // 챔피언 본체의 공격력은 바꾸지 않고 이번 돌진 피해에만 배율 전달
    // 컴포넌트가 없는 경우에는 기존처럼 1배. 0일 때는 최소 피해도 발생하지 않도록 생략
    const auto* Combat = M->FindComponentByClass<UWHChampionCombatComponent>();
    const float DamageMultiplier = Combat ? FMath::Max(0.f, Combat->ChargeDamageMultiplier) : 1.f;
    if (DamageMultiplier > 0.f)
    {
        Spec.Data->SetSetByCallerMagnitude(WHDamageTags::SetByCaller_Coefficient, DamageMultiplier);
        Spec.Data->AddDynamicAssetTag(FGameplayTag::RequestGameplayTag(TEXT("Combat.Damage.Melee")));
        Spec.Data->GetContext().AddHitResult(Hit, true);
        ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
    }
    // 피해로 사망한 경우는 BeginCarry에서 제외. 피해 배율 0이어도 붙잡기는 가능
    if (IsActive() && Stage == EStage::Charge && !M->IsDead())
    {
        if (!CarryComponent)
        {
            CarryComponent = M->FindComponentByClass<UWHChampionCarryComponent>();
            if (!CarryComponent)
            {
                CarryComponent = NewObject<UWHChampionCarryComponent>(M);
                CarryComponent->RegisterComponent();
            }
        }
        CarryComponent->OnCarryBlocked.AddUniqueDynamic(this, &ThisClass::OnCarriedPlayerBlocked);
        CarryComponent->BeginCarry(Cast<ACharacter>(Pawn));
    }
    UE_LOG(LogTemp, Log, TEXT("[ChampionCharge] Arm hit: %s -> %s"), *GetNameSafe(M), *GetNameSafe(Pawn));
}

void UWHChampionChargeAbility::CloseChargeHitbox()
{
    if (ChargeHitbox)
    {
        ChargeHitbox->EndAttack();
        ChargeHitbox->OnWeaponContact.RemoveAll(this);
        ChargeHitbox->DestroyComponent();
        ChargeHitbox = nullptr;
    }
}

void UWHChampionChargeAbility::OnCarriedPlayerBlocked(const FHitResult& Hit)
{
    BeginRecovery(true, &Hit);
}

void UWHChampionChargeAbility::ApplyWallImpactDamage(const FHitResult& WallHit)
{
    auto* M = Monster.Get();
    auto* Victim = CarryComponent ? CarryComponent->GetCarriedCharacter() : nullptr;
    // 시간 종료와 대상 소실은 실제 충돌 정보가 없음. 바닥이나 다른 캐릭터 접촉도 벽 피해에서 제외
    if (!M || !M->HasAuthority() || M->IsDead() || !IsValid(Victim)
        || !WallHit.bBlockingHit || WallHit.ImpactNormal.Z >= .5f || Cast<APawn>(WallHit.GetActor())) return;
    auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Victim);
    if (!ASC || FWHCombatStatics::IsInvulnerable(ASC)
        || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return;
    const auto* Combat = M->FindComponentByClass<UWHChampionCombatComponent>();
    const float Multiplier = Combat ? FMath::Max(0.f, Combat->ChargeWallImpactDamageMultiplier) : 1.f;
    if (Multiplier <= 0.f) return;
    auto Spec = MakeOutgoingGameplayEffectSpec(ChargeDamageEffect.Get());
    if (!Spec.IsValid()) return;
    Spec.Data->SetSetByCallerMagnitude(WHDamageTags::SetByCaller_Coefficient, Multiplier);
    Spec.Data->AddDynamicAssetTag(FGameplayTag::RequestGameplayTag(TEXT("Combat.Damage.Melee")));
    // 피해 문맥의 피격 대상은 벽이 아니라 붙잡힌 플레이어
    FHitResult VictimHit(Victim, Victim->GetCapsuleComponent(), Victim->GetActorLocation(), WallHit.ImpactNormal);
    Spec.Data->GetContext().AddHitResult(VictimHit, true);
    ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
    UE_LOG(LogTemp, Log, TEXT("[ChampionCharge] Wall impact: %s Multiplier=%.2f"), *GetNameSafe(Victim), Multiplier);
}

void UWHChampionChargeAbility::ReleaseCarriedPlayer()
{
    if (CarryComponent)
    {
        CarryComponent->OnCarryBlocked.RemoveAll(this);
        CarryComponent->ReleaseCarry();
    }
}

void UWHChampionChargeAbility::CancelCharge()
{
    if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void UWHChampionChargeAbility::RemoveChargeStaggerFilter()
{
    if (!ChargeStaggerFilter.IsValid()) return;
    if (auto* ASC = GetAbilitySystemComponentFromActorInfo())
        ASC->GameplayEffectApplicationQueries.RemoveAll([this](const FGameplayEffectApplicationQuery& Query)
        {
            return Query.GetHandle() == ChargeStaggerFilter;
        });
    ChargeStaggerFilter.Reset();
}

void UWHChampionChargeAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
    const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
    if (!IsEndAbilityValid(Handle, ActorInfo)) return;
    if (ScopeLockCount > 0)
    {
        Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
        return;
    }
    RemoveChargeStaggerFilter();
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(UpdateTimer);
    if (bWasCancelled && Monster.IsValid())
        if (auto* Settings = Monster->FindComponentByClass<UWHChampionCombatComponent>())
            Settings->LastChargeResult = EWHChampionChargeResult::Interrupted;
    if (StompWarning) { StompWarning->Destroy(); StompWarning = nullptr; }
    ReleaseCarriedPlayer();
    CloseChargeHitbox();
    ChargeHitActors.Reset();
    StopChargeRootMotion();
    StopStageTask();
    if (MovementTask)
    {
        MovementTask->OnFinish.RemoveAll(this);
        MovementTask->EndTask();
        MovementTask = nullptr;
    }
    if (auto* M = Monster.Get())
    {
        if (auto* ASC = GetAbilitySystemComponentFromActorInfo())
            if (ActiveMontage && ASC->GetCurrentMontage() == ActiveMontage) ASC->CurrentMontageStop(.15f);
        M->GetCharacterMovement()->StopMovementImmediately();
        if (bRotationSaved)
        {
            M->bUseControllerRotationYaw = bSavedControllerYaw;
            M->GetCharacterMovement()->bUseControllerDesiredRotation = bSavedDesiredRotation;
            M->GetCharacterMovement()->bOrientRotationToMovement = bSavedOrientMovement;
        }
    }
    RestoreRootMotionMode();
    bRotationSaved = false;
    ActiveMontage = nullptr;
    BrakeStrengthCurve = nullptr;
    Monster.Reset();
    Target.Reset();
    Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

bool UWHChampionChargeAbility::IsResolvingWallFall() const
{
    return Stage == EStage::Fall || Stage == EStage::Down || Stage == EStage::GetUp;
}

bool UWHChampionChargeAbility::PlaySequence(UAnimSequence* Sequence, bool bHoldLastPose)
{
    if (!Sequence) return false;
    // 원본 시퀀스에는 손대지 않음. 넘어짐만 마지막 자세를 유지하고 직접 기상으로 넘김
    auto* Montage = UAnimMontage::CreateSlotAnimationAsDynamicMontage(Sequence, TEXT("DefaultSlot"), .15f, .2f);
    if (!Montage) return false;
    Montage->bEnableAutoBlendOut = !bHoldLastPose;
    return PlayStage(Montage, Stage == EStage::Stomp ? StompPreparationRate : 1.f);
}

void UWHChampionChargeAbility::StartStomp()
{
    auto* M = Monster.Get();
    auto* Settings = M ? M->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
    Stage = EStage::Stomp;
    bStompHitProcessed = false;
    EndStageStartedAt = GetWorld()->GetTimeSeconds();
    if (!Settings || !M->GetMesh()->DoesSocketExist(TEXT("Ankle_L"))) { CancelCharge(); return; }
    auto* Sequence = Settings->ChargeStompAnimation.LoadSynchronous();
    if (!Sequence) { CancelCharge(); return; }
    // 실제 전환이 한 프레임 늦어져도 해제부터 타격까지는 같은 시간으로 유지
    StompHitDelay = StompImpactAt > 0. ? FMath::Max(.05f, static_cast<float>(StompImpactAt - EndStageStartedAt)) : .72f;
    StompPreparationRate = FMath::Max(.1f, Settings->ChargeStompHitTime / (StompHitDelay * FMath::Max(.01f, Sequence->RateScale)));
    StompTransitionAt = 0.;
    if (!StompWarning) PrepareStompWarning(StompHitDelay, FVector::ZeroVector);
    // 회복 종료 콜백의 실제 시각으로 경고 종료 시점 보정. 중심은 처음 표시한 곳에 유지
    if (StompWarning) StompWarning->InitializeWarning(StompRadius, StompHitDelay);
    if (!PlaySequence(Settings->ChargeStompAnimation.LoadSynchronous())) { CancelCharge(); return; }
}

void UWHChampionChargeAbility::PrepareStompWarning(float Delay, const FVector& RecoveryOffset)
{
    auto* M = Monster.Get();
    auto* Settings = M ? M->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
    if (!Settings || !M->HasAuthority() || !M->GetMesh()->DoesSocketExist(TEXT("Ankle_L"))) return;
    StompCenter = M->GetMesh()->GetSocketLocation(TEXT("Ankle_L")) + RecoveryOffset;
    StompRadius = FMath::Max(1.f, Settings->ChargeStompRadius);
    FCollisionQueryParams GroundQuery(SCENE_QUERY_STAT(ChampionStompGround), false, M);
    for (TActorIterator<APawn> It(GetWorld()); It; ++It) GroundQuery.AddIgnoredActor(*It);
    FHitResult Ground;
    if (GetWorld()->LineTraceSingleByChannel(Ground, StompCenter + FVector(0,0,100),
        StompCenter - FVector(0,0,250), ECC_Visibility, GroundQuery)) StompCenter = Ground.ImpactPoint;
    const FTransform Transform(FRotator(-90.f, 0.f, 0.f), StompCenter + FVector(0,0,2));
    StompWarning = GetWorld()->SpawnActorDeferred<AWHChampionStompWarning>(AWHChampionStompWarning::StaticClass(),
        Transform, M, M, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (StompWarning)
    {
        StompWarning->InitializeWarning(StompRadius, Delay);
        StompWarning->FinishSpawning(Transform);
    }
}

void UWHChampionChargeAbility::ApplyStompDamage()
{
    auto* M = Monster.Get();
    auto* Settings = M ? M->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
    if (!M || !M->HasAuthority() || M->IsDead() || !Settings) return;
    UWHMonsterAudioComponent::Emit(M,TEXT("GroundImpact"),StompCenter);
    UWHMonsterAudioComponent::Emit(M,TEXT("Shockwave"),StompCenter);
    if (Settings->ChargeStompDamageMultiplier<=0.f) return;
    if (!M->GetMesh()->DoesSocketExist(TEXT("Ankle_L"))) return;
    // 이미 놓아준 플레이어도 착지 전에 범위 밖으로 피하면 맞지 않음
    // 경고를 시작할 때 확정한 바닥 중심과 반경으로만 판정
    const FVector Center = StompCenter;
    AWHBossFallingRock::BreakInWave(M,Center,0.f,StompRadius);
    for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
    {
        auto* Victim = *It;
        if (!Victim->IsPlayerControlled()) continue;
        const FVector Location = Victim->GetActorLocation();
        const float FootZ = Location.Z - Victim->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        if (FMath::Abs(FootZ - Center.Z) > 80.f
            || FVector::Dist2D(Center, Location) > StompRadius
                + Victim->GetCapsuleComponent()->GetScaledCapsuleRadius()) continue;
        auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Victim);
        if (!ASC || FWHCombatStatics::IsInvulnerable(ASC)
            || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) continue;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(ChampionStomp), false, M);
        Query.AddIgnoredActor(Victim);
        if (GetWorld()->LineTraceTestByChannel(Center + FVector(0, 0, 20), Location, ECC_Visibility, Query)) continue;
        auto Spec = MakeOutgoingGameplayEffectSpec(ChargeDamageEffect.Get());
        if (!Spec.IsValid()) continue;
        Spec.Data->SetSetByCallerMagnitude(WHDamageTags::SetByCaller_Coefficient, Settings->ChargeStompDamageMultiplier);
        Spec.Data->AddDynamicAssetTag(FGameplayTag::RequestGameplayTag(TEXT("Combat.Damage.Melee")));
        const FHitResult Hit(Victim, Victim->GetCapsuleComponent(), Location, FVector::UpVector);
        Spec.Data->GetContext().AddHitResult(Hit, true);
        ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
        UE_LOG(LogTemp, Log, TEXT("[ChampionCharge] Stomp hit: %s"), *GetNameSafe(Victim));
        if (!IsActive() || M->IsDead()) return;
    }
}



// 상태가 실제로 해제된 때부터 유예를 계산. 경직 중 돌진 확정타가 되는 것을 막음
bool UWHChampionChargeAbility::CanLaunchJumpFollowup()
{
    if (!bJumpFollowup) return true;
    if (!Target.IsValid() || !Monster.IsValid() || !GetWorld()) return false;
    const double Now=GetWorld()->GetTimeSeconds();
    const auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target.Get());
    const bool bReacting=ASC && (ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.HitReact")))
        || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Staggered"))));
    if (bReacting) { JumpTargetFreeSince=-1.; return false; }
    if (JumpTargetFreeSince<0.) JumpTargetFreeSince=Now;
    const auto* Settings=Monster->FindComponentByClass<UWHChampionCombatComponent>();
    const float Grace=Settings ? FMath::Max(0.f,Settings->JumpFollowupDodgeGrace) : .25f;
    return Now>=JumpLaunchNotBefore && Now-JumpTargetFreeSince>=Grace;
}
