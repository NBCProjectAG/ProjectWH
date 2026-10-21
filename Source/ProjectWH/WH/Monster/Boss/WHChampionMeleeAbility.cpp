#include "WHChampionMeleeAbility.h"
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

void UWHChampionMeleeAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
    const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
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
    for (const auto& Pattern : AttackPatterns)
        if (Pattern.Montage && Pattern.SelectionWeight > 0.f && Distance <= Pattern.StartDistance)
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
    Monster->SetActorRotation(FRotator(0.f, (Target->GetActorLocation() - Monster->GetActorLocation()).Rotation().Yaw, 0.f));
    auto* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, TEXT("ChampionMelee"), Selected->Montage,
        FMath::Max(.1f, Selected->PlayRate), NAME_None, true);
    if (!Task) { CancelSwordAttack(); return; }
    Task->OnCompleted.AddDynamic(this, &ThisClass::FinishSwordAttack);
    Task->OnInterrupted.AddDynamic(this, &ThisClass::CancelSwordAttack);
    Task->OnCancelled.AddDynamic(this, &ThisClass::CancelSwordAttack);
    UE_LOG(LogTemp, Log, TEXT("[ChampionMelee] Pattern=%s Montage=%s"), *Selected->PatternName.ToString(), *GetNameSafe(Selected->Montage.Get()));
    Task->ReadyForActivation();
    if (IsActive() && Selected->PatternName == ComboTrackingPattern
        && ComboTrackingEndTime > ComboTrackingStartTime && ComboTrackingMaxAngle > 0.f && ComboTrackingTurnSpeed > 0.f)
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
    if (Position >= ComboTrackingEndTime) { StopComboTracking(); return; }
    if (Position < ComboTrackingStartTime || !SwordHitbox.IsValid() || SwordHitbox->IsHitWindowOpen()) return;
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
        Direction.Rotation().Yaw, ComboTrackingMaxAngle, ComboTrackingTurnSpeed * DeltaTime);
    Monster->SetActorRotation(FRotator(0.f, Yaw, 0.f));
}

void UWHChampionMeleeAbility::StopComboTracking()
{
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(ComboTrackingTimer);
    ComboTarget.Reset();
    ComboMontage.Reset();
}
