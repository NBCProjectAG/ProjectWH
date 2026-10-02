#include "WHGA_BossCharge.h"

#include "WH/Boss/WHBossMonsterBase.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"

#include "AIController.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "GameplayEffect.h"
#include "Engine/World.h"

UWHGA_BossCharge::UWHGA_BossCharge()
{
    InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;

    // AI 판단, 이동, 피격 모두 서버에서 처리
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
}

void UWHGA_BossCharge::ActivateAbility(
    const FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo,
    const FGameplayAbilityActivationInfo ActivationInfo,
    const FGameplayEventData* TriggerEventData)
{
    Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

    AWHBossMonsterBase* Boss = ActorInfo
        ? Cast<AWHBossMonsterBase>(ActorInfo->AvatarActor.Get())
        : nullptr;

    AAIController* Controller = Boss
        ? Cast<AAIController>(Boss->GetController())
        : nullptr;

    UBlackboardComponent* BB = Controller
        ? Controller->GetBlackboardComponent()
        : nullptr;

    AActor* Target = BB
        ? Cast<AActor>(BB->GetValueAsObject(TEXT("TargetActor")))
        : nullptr;

    if (IsValid(Boss) == false
        || Boss->HasAuthority() == false
        || IsValid(Target) == false
        || ChargeSpeed <= 0.f
        || ChargeDistance <= 0.f)
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    FVector Direction = Target->GetActorLocation() - Boss->GetActorLocation();
    Direction.Z = 0.f;
    Direction = Direction.GetSafeNormal();

    if (Direction.IsNearlyZero()
        || CommitAbility(Handle, ActorInfo, ActivationInfo) == false)
    {
        EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
        return;
    }

    ChargingBoss = Boss;
    ChargeTarget = Target;
    ChargeDirection = Direction;
    DistanceMoved = 0.f;
    LastUpdateTime = Boss->GetWorld()->GetTimeSeconds();

    Boss->SetActorRotation(Direction.Rotation());

    // 타이머는 서버에서만 실행된다. 위치는 보스 액터 이동 복제로 전파된다.
    Boss->GetWorld()->GetTimerManager().SetTimer(
        ChargeTimerHandle,
        this,
        &UWHGA_BossCharge::MoveCharge,
        0.02f,
        true);
}

void UWHGA_BossCharge::MoveCharge()
{
    AWHBossMonsterBase* Boss = ChargingBoss.Get();
    if (!IsActive() || !IsValid(Boss)
        || !Boss->HasAuthority())
    {
        return;
    }

    UWorld* World = Boss->GetWorld();
    if (!World)
    {
        EndAbility(
            CurrentSpecHandle,
            CurrentActorInfo,
            CurrentActivationInfo,
            true,
            true);
        return;
    }

    const float Now = World->GetTimeSeconds();
    const float DeltaTime = FMath::Max(0.f, Now - LastUpdateTime);
    LastUpdateTime = Now;

    const float Remaining = FMath::Max(0.f, ChargeDistance - DistanceMoved);

    const float Step = FMath::Min(ChargeSpeed * DeltaTime, Remaining);

    if (Step <= KINDA_SMALL_NUMBER)
    {
        if (Remaining <= KINDA_SMALL_NUMBER)
        {
            EndAbility(
                CurrentSpecHandle,
                CurrentActorInfo,
                CurrentActivationInfo,
                true,
                false);
        }
        return;
    }

    const FVector Start = Boss->GetActorLocation();
    const FVector Destination =
        Start + ChargeDirection * Step;

    FHitResult Hit;
    Boss->SetActorLocation(
        Destination,
        true, // 캡슐 스윕: 벽과 플레이어를 통과하지 않음
        &Hit,
        ETeleportType::None);

    DistanceMoved += FVector::Dist2D(Start, Boss->GetActorLocation());

    if (Hit.bBlockingHit)
    {
        if (Hit.GetActor() == ChargeTarget.Get())
        {
            ApplyChargeDamage(Hit.GetActor());
        }

        EndAbility(
            CurrentSpecHandle,
            CurrentActorInfo,
            CurrentActivationInfo,
            true,
            false);
        return;
    }

    if (DistanceMoved >= ChargeDistance - KINDA_SMALL_NUMBER)
    {
        EndAbility(
            CurrentSpecHandle,
            CurrentActorInfo,
            CurrentActivationInfo,
            true,
            false);
    }
}

void UWHGA_BossCharge::ApplyChargeDamage(AActor* HitActor)
{
    if (!IsValid(HitActor)
        || HitActor != ChargeTarget.Get()
        || ChargeDamage <= 0.f)
    {
        return;
    }

    UAbilitySystemComponent* TargetASC =
        UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(
            HitActor);

    if (!TargetASC)
    {
        return;
    }

    // 예제용 즉시 GameplayEffect. 대상 AttributeSet의
    // PostGameplayEffectExecute 및 체력 복제 경로를 사용한다.
    UGameplayEffect* DamageEffect =
        NewObject<UGameplayEffect>(this);

    DamageEffect->DurationPolicy =
        EGameplayEffectDurationType::Instant;

    FGameplayModifierInfo Modifier;
    Modifier.Attribute =
        UWHCharacterAttributeSet::GetHealthAttribute();
    Modifier.ModifierOp = EGameplayModOp::Additive;
    Modifier.ModifierMagnitude =
        FScalableFloat(-ChargeDamage);

    DamageEffect->Modifiers.Add(Modifier);

    FGameplayEffectSpec DamageSpec(
        DamageEffect,
        MakeEffectContext(
            CurrentSpecHandle,
            CurrentActorInfo),
        1.f);

    TargetASC->ApplyGameplayEffectSpecToSelf(DamageSpec);
}

void UWHGA_BossCharge::EndAbility(
    const FGameplayAbilitySpecHandle Handle,
    const FGameplayAbilityActorInfo* ActorInfo,
    const FGameplayAbilityActivationInfo ActivationInfo,
    bool bReplicateEndAbility,
    bool bWasCancelled)
{
    if (AWHBossMonsterBase* Boss = ChargingBoss.Get())
    {
        Boss->GetWorldTimerManager().ClearTimer(
            ChargeTimerHandle);
    }

    ChargingBoss.Reset();
    ChargeTarget.Reset();
    DistanceMoved = 0.f;

    Super::EndAbility(
        Handle,
        ActorInfo,
        ActivationInfo,
        bReplicateEndAbility,
        bWasCancelled);
}