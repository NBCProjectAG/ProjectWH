#include "WHChampionMeleeAbility.h"
#include "WH/Monster/Audio/WHMonsterAudioComponent.h"
#include "WH/Monster/Boss/Champion/WHChampionCombatComponent.h"
#include "WH/Monster/Hitbox/WHMonsterWeaponHitbox.h"
#include "Engine/World.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Combat/WHCombatStatics.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayEffect.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimInstance.h"

bool UWHChampionMeleeAbility::IsPatternAvailable(const FWHMonsterMeleePattern& Pattern, float Distance,
    double Now, bool bForceQuickTurn, bool bCanKickCombo) const
{
    return Pattern.Montage && Pattern.SelectionWeight > 0.f && Distance <= Pattern.StartDistance
        && (bForceQuickTurn ? Pattern.PatternName == QuickTurnPattern : Pattern.PatternName != QuickTurnPattern)
        && (Pattern.PatternName != TEXT("SwordKickCharge") || bCanKickCombo)
        && (Pattern.PatternName != QuickTurnPattern || Now >= NextQuickTurnTime)
        && (Pattern.PatternName != RunningSlamPattern
            || (Now >= NextRunningSlamTime && LastMeleePattern != RunningSlamPattern));
}

bool UWHChampionMeleeAbility::CanStartAvailableMeleeAttack(const AWHMonsterCharacterBase* Monster, const AActor* Target) const
{
    if (!CanStartMeleeAttack(Monster, Target)) return false;
    const double Now = Monster->GetWorld()->GetTimeSeconds();
    const auto* Combat = Monster->FindComponentByClass<UWHChampionCombatComponent>();
    const bool bCanKickCombo = Combat && Combat->bEnablePushKickCombo && Combat->PushKickAbilityClass
        && Combat->ApproachAbilityClass && Now >= Combat->NextApproachTime;
    const float Distance = FVector::Dist2D(Monster->GetActorLocation(), Target->GetActorLocation());
    for (const auto& Pattern : AttackPatterns)
        if (IsPatternAvailable(Pattern, Distance, Now, false, bCanKickCombo)) return true;
    return false;
}

void UWHChampionMeleeAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
    const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
    // 예약은 이번 발동에서만 소비. 실패나 취소 뒤에 일반 공격까지 바꾸지 않음
    bKickComboActive = false;
    const bool bForceQuickTurn = bQuickTurnRequested;
    bQuickTurnRequested = false;
    // 부모의 전방 구체 타격 이벤트는 등록하지 않고 검 판정으로만 공격
    UGameplayAbility::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
    auto* Monster = ActorInfo ? Cast<AWHMonsterCharacterBase>(ActorInfo->AvatarActor.Get()) : nullptr;
    auto* AI = Monster ? Cast<AAIController>(Monster->GetController()) : nullptr;
    auto* Target = AI && AI->GetBlackboardComponent() ? Cast<AActor>(AI->GetBlackboardComponent()->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
    auto* Hitbox = Monster ? Monster->FindComponentByClass<UWHMonsterWeaponHitbox>() : nullptr;
    if (!Monster || !Monster->HasAuthority() || !Hitbox || !DamageEffectClass || !CanStartMeleeAttack(Monster, Target)
        || !Monster->GetMesh()->GetAnimInstance())
    {
        CancelSwordAttack();
        return;
    }
    const float Distance = FVector::Dist2D(Monster->GetActorLocation(), Target->GetActorLocation());
    TArray<const FWHMonsterMeleePattern*> Candidates;
    float Total = 0.f;
    const auto* Combat = Monster->FindComponentByClass<UWHChampionCombatComponent>();
    const bool bCanKickCombo = Combat && Combat->bEnablePushKickCombo && Combat->PushKickAbilityClass
        && Combat->ApproachAbilityClass && GetWorld()->GetTimeSeconds() >= Combat->NextApproachTime;
    for (const auto& Pattern : AttackPatterns)
        if (IsPatternAvailable(Pattern, Distance, GetWorld()->GetTimeSeconds(), bForceQuickTurn, bCanKickCombo))
        {
            Candidates.Add(&Pattern);
            Total += Pattern.SelectionWeight;
        }
    if (Candidates.IsEmpty() || !CommitAbility(Handle, ActorInfo, ActivationInfo))
    {
        CancelSwordAttack();
        return;
    }
    float Roll = FMath::FRand() * Total;
    const FWHMonsterMeleePattern* Selected = Candidates.Last();
    for (const auto* Pattern : Candidates)
    {
        Roll -= Pattern->SelectionWeight;
        if (Roll < 0.f) { Selected = Pattern; break; }
    }
    // 방향 전환 단타도 가까이 남아 있는 상대에게 발차기 후속타 가능
    // 돌진 쿨타임이 남았으면 기존 단타 종료/간보기 흐름 유지
    bKickComboActive = bCanKickCombo && (Selected->PatternName == TEXT("SwordKickCharge") || Selected->PatternName == QuickTurnPattern);
    Attacker = Monster;
    SwordHitbox = Hitbox;
    Hitbox->OnWeaponContact.AddUniqueDynamic(this, &ThisClass::ApplySwordHit);
    Hitbox->BeginAttack();
    Monster->StopBlocking();
    AI->StopMovement();
    auto* Movement = Monster->GetCharacterMovement();
    Movement->StopMovementImmediately();
    bSavedControllerYaw = Monster->bUseControllerRotationYaw;
    bSavedDesiredRotation = Movement->bUseControllerDesiredRotation;
    bSavedOrientMovement = Movement->bOrientRotationToMovement;
    bRotationSaved = true;
    Monster->bUseControllerRotationYaw = false;
    Movement->bUseControllerDesiredRotation = false;
    Movement->bOrientRotationToMovement = false;
    // 공격 시작 시 바라보기. 실제 베기는 고정하고, 연격 준비 구간에서만 아래 타이머로 보정
    const bool bQuickTurn = Selected->PatternName == QuickTurnPattern;
    if (bQuickTurn)
        NextQuickTurnTime = GetWorld()->GetTimeSeconds() + FMath::Max(0.f, QuickTurnCooldown);
    // 빠른 단타는 현재 방향에서 출발. 준비 중에만 회전해서 시작 순간의 방향 튐 방지
    if (!bQuickTurn)
        Monster->SetActorRotation(FRotator(0.f, (Target->GetActorLocation() - Monster->GetActorLocation()).Rotation().Yaw, 0.f));
    auto* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, TEXT("ChampionMelee"), Selected->Montage,
        FMath::Max(.1f, Selected->PlayRate), NAME_None, true);
    if (!Task) { CancelSwordAttack(); return; }
    Task->OnCompleted.AddDynamic(this, &ThisClass::FinishSwordAttack);
    Task->OnBlendOut.AddDynamic(this, &ThisClass::BlendIntoKick);
    Task->OnInterrupted.AddDynamic(this, &ThisClass::CancelSwordAttack);
    Task->OnCancelled.AddDynamic(this, &ThisClass::CancelSwordAttack);
    UE_LOG(LogTemp, Log, TEXT("[ChampionMelee] Pattern=%s Montage=%s"), *Selected->PatternName.ToString(), *GetNameSafe(Selected->Montage.Get()));
    // 선택·커밋과 재생 태스크 생성이 끝난 뒤 재사용 제한을 기록한다.
    LastMeleePattern = Selected->PatternName;
    if (LastMeleePattern == RunningSlamPattern)
        NextRunningSlamTime = GetWorld()->GetTimeSeconds() + FMath::Max(0.f, RunningSlamCooldown);
    Task->ReadyForActivation();
    bQuickTurnActive = bQuickTurn;
    ActiveTrackingStart = bQuickTurn ? 0.f : ComboTrackingStartTime;
    ActiveTrackingEnd = bQuickTurn ? QuickTurnEndTime : ComboTrackingEndTime;
    ActiveTrackingAngle = bQuickTurn ? 180.f : ComboTrackingMaxAngle;
    ActiveTrackingSpeed = bQuickTurn ? QuickTurnSpeed : ComboTrackingTurnSpeed;
    if (IsActive() && (bQuickTurn || Selected->PatternName == ComboTrackingPattern)
        && ActiveTrackingEnd > ActiveTrackingStart && ActiveTrackingAngle > 0.f && ActiveTrackingSpeed > 0.f)
    {
        ComboTarget = Target;
        ComboMontage = Selected->Montage;
        ComboStartYaw = Monster->GetActorRotation().Yaw;
        LastComboTrackingTime = GetWorld()->GetTimeSeconds();
        GetWorld()->GetTimerManager().SetTimer(ComboTrackingTimer, this, &ThisClass::UpdateComboTracking, .016f, true);
    }
}

void UWHChampionMeleeAbility::ApplySwordHit(const FHitResult& Hit)
{
    auto* Monster = Cast<AWHMonsterCharacterBase>(Attacker.Get());
    auto* Target = Cast<APawn>(Hit.GetActor());
    if (!IsActive() || !Monster || !Monster->HasAuthority() || Monster->IsDead() || !IsValid(Target) || !Target->IsPlayerControlled()) return;
    auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
    if (!ASC || FWHCombatStatics::IsInvulnerable(ASC)
        || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return;
    // 벽 너머의 플레이어는 칼 상자와 겹쳐도 제외
    FCollisionQueryParams Params(SCENE_QUERY_STAT(ChampionSwordWall), false, Monster);
    Params.AddIgnoredActor(Target);
    if (GetWorld()->LineTraceTestByChannel(Monster->GetActorLocation(), Target->GetActorLocation(), ECC_Visibility, Params)) return;
    auto Spec = MakeOutgoingGameplayEffectSpec(DamageEffectClass);
    if (!Spec.IsValid()) return;
    Spec.Data->AddDynamicAssetTag(FGameplayTag::RequestGameplayTag(TEXT("Combat.Damage.Melee")));
    Spec.Data->GetContext().AddHitResult(Hit, true);
    ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
    UWHMonsterAudioComponent::Emit(Monster,TEXT("WeaponHit"),Target->GetActorLocation());
    UE_LOG(LogTemp, Log, TEXT("[ChampionMelee] Sword hit: %s -> %s"), *GetNameSafe(Monster), *GetNameSafe(Target));
}

void UWHChampionMeleeAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
    const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
    if (!IsEndAbilityValid(Handle, ActorInfo)) return;
    if (ScopeLockCount > 0)
    {
        UGameplayAbility::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
        return;
    }
    StopComboTracking();
    // 사망·취소·정상 종료 모두 판정을 먼저 닫아서 남은 노티파이가 타격하지 못하게 함
    if (SwordHitbox.IsValid())
    {
        SwordHitbox->EndAttack();
        SwordHitbox->OnWeaponContact.RemoveDynamic(this, &ThisClass::ApplySwordHit);
    }
    SwordHitbox.Reset();
    if (bRotationSaved && Attacker.IsValid())
    {
        Attacker->bUseControllerRotationYaw = bSavedControllerYaw;
        Attacker->GetCharacterMovement()->bUseControllerDesiredRotation = bSavedDesiredRotation;
        Attacker->GetCharacterMovement()->bOrientRotationToMovement = bSavedOrientMovement;
    }
    bRotationSaved = false;
    Attacker.Reset();
    UGameplayAbility::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

bool UWHChampionMeleeAbility::RequestQuickTurnFollowup(AWHMonsterCharacterBase* Monster, AActor* Target)
{
    bQuickTurnRequested = false;
    // 빠른 단타 뒤에는 재연계하지 않고 간보기. 취소된 공격은 행동 트리에서 이 함수를 호출하지 않음
    if (IsActive() || bQuickTurnActive || bKickComboActive || !IsValid(Monster) || !Monster->HasAuthority() || Monster->IsDead()
        || !IsValid(Target) || !GetWorld() || GetWorld()->GetTimeSeconds() < NextQuickTurnTime) return false;
    auto* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
    if (!TargetASC || TargetASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) return false;
    const FVector Direction = Target->GetActorLocation() - Monster->GetActorLocation();
    if (Direction.SizeSquared2D() <= KINDA_SMALL_NUMBER
        || Direction.Size2D() > FMath::Max(0.f, QuickTurnFollowupDistance)) return false;
    const float Angle = FMath::Abs(FMath::FindDeltaAngleDegrees(Monster->GetActorRotation().Yaw, Direction.Rotation().Yaw));
    if (Angle <= FMath::Clamp(QuickTurnFollowupAngle, 0.f, 180.f)) return false;
    // 공용 근접 거리 검사가 높이와 벽 차단도 확인. 다른 패턴의 긴 사거리로 단타를 허용하지 않음
    for (const auto& Pattern : AttackPatterns)
    {
        if (Pattern.PatternName == QuickTurnPattern && Pattern.Montage && Pattern.SelectionWeight > 0.f
            && Direction.Size2D() <= FMath::Max(0.f, Pattern.StartDistance)
            && CanStartMeleeAttack(Monster, Target))
        {
            bQuickTurnRequested = true;
            return true;
        }
    }
    return false;
}

void UWHChampionMeleeAbility::BlendIntoKick()
{
    if (!IsActive() || !bKickComboActive) return;
    auto* Monster = Cast<AWHMonsterCharacterBase>(Attacker.Get());
    auto* Settings = Monster ? Monster->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
    auto* AI = Monster ? Cast<AAIController>(Monster->GetController()) : nullptr;
    auto* Target = AI && AI->GetBlackboardComponent() ? Cast<AActor>(AI->GetBlackboardComponent()->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
    if (!Settings || !IsValid(Target)) { bKickComboActive = false; return; }
    const FVector ToTarget = Target->GetActorLocation() - Monster->GetActorLocation();
    // 공격 뒤 멀리 빠지거나 등 뒤로 회피한 상대를 억지로 따라 차지 않음
    if (ToTarget.Size2D() > Settings->PushKickMaxDistance || FMath::Abs(ToTarget.Z) > 100.f
        || FMath::Abs(FMath::FindDeltaAngleDegrees(Monster->GetActorRotation().Yaw, ToTarget.Rotation().Yaw)) > 45.f
        || !AI->LineOfSightTo(Target)) { bKickComboActive = false; return; }
    // 검 판정이 아직 열려 있으면 종료 시점까지 기다려 타격 구간을 자르지 않음
    if (SwordHitbox.IsValid() && SwordHitbox->IsHitWindowOpen()) return;
    FinishSwordAttack();
}

void UWHChampionMeleeAbility::FinishSwordAttack()
{
    if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}
void UWHChampionMeleeAbility::CancelSwordAttack()
{
    if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

float UWHChampionMeleeAbility::CalculateTrackingYaw(float StartYaw, float CurrentYaw, float TargetYaw, float MaxAngle, float MaxStep)
{
    const float Limit = FMath::Clamp(MaxAngle, 0.f, 180.f);
    const float TargetOffset = FMath::Clamp(FMath::FindDeltaAngleDegrees(StartYaw, TargetYaw), -Limit, Limit);
    const float CurrentOffset = FMath::FindDeltaAngleDegrees(StartYaw, CurrentYaw);
    // 각도 경계를 지나도 시작 방향 기준의 허용 범위 안에서만 회전
    const float NextOffset = FMath::Clamp(CurrentOffset + FMath::Clamp(TargetOffset - CurrentOffset,
        -FMath::Max(0.f, MaxStep), FMath::Max(0.f, MaxStep)), -Limit, Limit);
    return FRotator::NormalizeAxis(StartYaw + NextOffset);
}

void UWHChampionMeleeAbility::UpdateComboTracking()
{
    auto* Monster = Cast<AWHMonsterCharacterBase>(Attacker.Get());
    auto* Target = ComboTarget.Get();
    auto* Anim = Monster && Monster->GetMesh() ? Monster->GetMesh()->GetAnimInstance() : nullptr;
    auto* Montage = ComboMontage.Get();
    if (!IsActive() || !Monster || !Monster->HasAuthority() || Monster->IsDead() || !IsValid(Target)
        || !Anim || !Montage || !Anim->Montage_IsActive(Montage) || Anim->Montage_GetIsStopped(Montage))
    {
        StopComboTracking();
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    const float DeltaTime = FMath::Clamp(static_cast<float>(Now - LastComboTrackingTime), 0.f, .1f);
    LastComboTrackingTime = Now;
    const float Position = Anim->Montage_GetPosition(Montage);
    // 단타는 타격 노티파이가 앞당겨져도 판정이 열린 순간부터 방향 고정
    if (Position >= ActiveTrackingEnd || (bQuickTurnActive && SwordHitbox.IsValid() && SwordHitbox->IsHitWindowOpen()))
    { StopComboTracking(); return; }
    if (Position < ActiveTrackingStart || !SwordHitbox.IsValid() || SwordHitbox->IsHitWindowOpen()) return;
    auto* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
    if (TargetASC && TargetASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"))))
    {
        StopComboTracking();
        return;
    }
    // 공격 도중 다른 플레이어로 갈아타지 않고 처음 정한 대상만 추적. 벽 뒤로 숨으면 보정 중지
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ChampionComboTracking), false, Monster);
    Query.AddIgnoredActor(Target);
    if (GetWorld()->LineTraceTestByChannel(Monster->GetActorLocation(), Target->GetActorLocation(), ECC_Visibility, Query)) return;
    const FVector Direction = Target->GetActorLocation() - Monster->GetActorLocation();
    if (Direction.SizeSquared2D() <= KINDA_SMALL_NUMBER) return;
    const float Yaw = CalculateTrackingYaw(ComboStartYaw, Monster->GetActorRotation().Yaw,
        Direction.Rotation().Yaw, ActiveTrackingAngle, ActiveTrackingSpeed * DeltaTime);
    Monster->SetActorRotation(FRotator(0.f, Yaw, 0.f));
}

void UWHChampionMeleeAbility::StopComboTracking()
{
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(ComboTrackingTimer);
    ComboTarget.Reset();
    ComboMontage.Reset();
}
