#include "WHGA_SkullKnight_Charge.h"

#include "AIController.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayEffect.h"
#include "TimerManager.h"
#include "WH/Boss/WHBossMonsterBase.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Combat/WHCombatStatics.h"

UWHGA_SkullKnight_Charge::UWHGA_SkullKnight_Charge()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
}

void UWHGA_SkullKnight_Charge::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	// 현재 비어 있는 BossAttackBase를 전제로 한다. BP ActivateAbility 이벤트는 함께 구현하지 않는다.
	Boss = ActorInfo ? Cast<AWHBossMonsterBase>(ActorInfo->AvatarActor.Get()) : nullptr;
	AAIController* AI = Boss.IsValid() ? Cast<AAIController>(Boss->GetController()) : nullptr;
	UBlackboardComponent* BB = AI ? AI->GetBlackboardComponent() : nullptr;
	AttackTarget = BB ? Cast<AActor>(BB->GetValueAsObject(TargetKey)) : nullptr;
	const AWHCharacter* Player = Cast<AWHCharacter>(AttackTarget.Get());
	if (!Boss.IsValid() || !Boss->HasAuthority() || Boss->IsDead()
		|| !IsValid(Player) || Player->IsDead() || !DamageEffectClass
		|| ChargeSpeed <= 0.0f || ChargeDistance <= 0.0f
		|| !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	HitActors.Reset();
	bCharging = false;
	bRecovering = false;
	AI->StopMovement();
	Boss->GetCharacterMovement()->StopMovementImmediately();
	PhaseEndTime = GetWorld()->GetTimeSeconds() + FMath::Max(0.0f, WindupSeconds);
	// Ability에는 일반 Actor Tick이 없으므로 서버 타이머로 단계/피해를 갱신한다.
	GetWorld()->GetTimerManager().SetTimer(UpdateTimer, this,
		&UWHGA_SkullKnight_Charge::UpdateAttack, 0.02f, true);
}

void UWHGA_SkullKnight_Charge::UpdateAttack()
{
	if (!IsActive()) return;
	if (!Boss.IsValid() || Boss->IsDead())
	{
		Finish(true);
		return;
	}
	if (bCharging)
	{
		SweepDamage();
	}
	else if (GetWorld()->GetTimeSeconds() >= PhaseEndTime)
	{
		if (bRecovering) Finish(false);
		else StartCharge();
	}
}

void UWHGA_SkullKnight_Charge::StartCharge()
{
	const AWHCharacter* Player = Cast<AWHCharacter>(AttackTarget.Get());
	if (!IsValid(Player) || Player->IsDead() || !Player->IsPlayerControlled())
	{
		Finish(true);
		return;
	}

	// 출발 순간 방향을 확정한다. 돌진 중에는 타깃을 추적하지 않는다.
	ChargeDirection = (Player->GetActorLocation() - Boss->GetActorLocation()).GetSafeNormal2D();
	if (ChargeDirection.IsNearlyZero()) ChargeDirection = Boss->GetActorForwardVector().GetSafeNormal2D();
	UCharacterMovementComponent* Move = Boss->GetCharacterMovement();
	UCapsuleComponent* Capsule = Boss->GetCapsuleComponent();
	bSavedOrientToMovement = Move->bOrientRotationToMovement;
	bSavedControllerDesiredRotation = Move->bUseControllerDesiredRotation;
	bSavedUseControllerYaw = Boss->bUseControllerRotationYaw;
	SavedPawnResponse = Capsule->GetCollisionResponseToChannel(ECC_Pawn);
	bChangedMovement = true;
	Move->bOrientRotationToMovement = false;
	Move->bUseControllerDesiredRotation = false;
	Boss->bUseControllerRotationYaw = false;
	Boss->SetActorRotation(ChargeDirection.Rotation());
	// 플레이어와 물리적으로 막히지 않고 통과한다. 피해는 별도 Sweep으로 처리한다.
	Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Capsule->OnComponentHit.AddUniqueDynamic(this, &UWHGA_SkullKnight_Charge::OnCapsuleHit);
	PreviousLocation = Boss->GetActorLocation();
	bCharging = true;
	MotionTask = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(
		this, TEXT("SkullKnightCharge"), ChargeDirection, ChargeSpeed,
		ChargeDistance / ChargeSpeed, false, nullptr,
		ERootMotionFinishVelocityMode::SetVelocity, FVector::ZeroVector, 0.0f, true);
	if (!MotionTask)
	{
		Finish(true);
		return;
	}
	MotionTask->OnFinish.AddDynamic(this, &UWHGA_SkullKnight_Charge::OnChargeFinished);
	MotionTask->ReadyForActivation();
	SweepDamage();
}

void UWHGA_SkullKnight_Charge::SweepDamage()
{
	if (!Boss.IsValid()) return;
	const FVector CurrentLocation = Boss->GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BossCharge), false, Boss.Get());
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	TArray<FHitResult> Hits;
	GetWorld()->SweepMultiByObjectType(Hits, PreviousLocation, CurrentLocation,
		FQuat::Identity, Objects, FCollisionShape::MakeSphere(FMath::Max(1.0f, DamageRadius)), Params);
	PreviousLocation = CurrentLocation;
	for (const FHitResult& Hit : Hits)
	{
		AWHCharacter* Player = Cast<AWHCharacter>(Hit.GetActor());
		if (!IsValid(Player) || Player->IsDead() || !Player->IsPlayerControlled() || HitActors.Contains(Player)) continue;
		UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Player);
		if (!TargetASC) continue;
		// 무적 상태로 회피한 경우도 이번 돌진에서 재타격하지 않는다.
		HitActors.Add(Player);
		if (FWHCombatStatics::IsInvulnerable(TargetASC)) continue;
		FGameplayEffectSpecHandle Spec = MakeOutgoingGameplayEffectSpec(DamageEffectClass);
		if (Spec.IsValid())
		{
			FGameplayEffectContextHandle Context = Spec.Data->GetContext();
			Context.AddHitResult(Hit, true);
			TargetASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
		}
		// 피해 적용으로 다른 로직이 이 Ability를 취소했을 수 있다.
		if (!IsActive() || !bCharging) return;
	}
}

void UWHGA_SkullKnight_Charge::OnCapsuleHit(UPrimitiveComponent* HitComponent,
	AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	// 바닥 접촉은 무시하고 전방을 가로막는 벽/장애물에서 종료한다.
	if (bCharging && Hit.bBlockingHit && FMath::Abs(Hit.ImpactNormal.Z) < 0.5f
		&& FVector::DotProduct(Hit.ImpactNormal, ChargeDirection) < -0.2f)
	{
		OnChargeFinished();
	}
}

void UWHGA_SkullKnight_Charge::OnChargeFinished()
{
	if (!IsActive() || !bCharging) return;
	SweepDamage(); // 마지막 판정 구간도 검사한다.
	if (!IsActive() || !bCharging) return;
	bCharging = false;
	StopChargeMovement();
	bRecovering = true;
	PhaseEndTime = GetWorld()->GetTimeSeconds() + FMath::Max(0.0f, RecoverySeconds);
}

void UWHGA_SkullKnight_Charge::StopChargeMovement()
{
	if (MotionTask)
	{
		UAbilityTask_ApplyRootMotionConstantForce* Task = MotionTask;
		MotionTask = nullptr;
		Task->OnFinish.RemoveDynamic(this, &UWHGA_SkullKnight_Charge::OnChargeFinished);
		Task->EndTask();
	}
	if (Boss.IsValid() && bChangedMovement)
	{
		UCapsuleComponent* Capsule = Boss->GetCapsuleComponent();
		UCharacterMovementComponent* Move = Boss->GetCharacterMovement();
		Capsule->OnComponentHit.RemoveDynamic(this, &UWHGA_SkullKnight_Charge::OnCapsuleHit);
		// 사망 처리에서 변경한 충돌/이동 상태를 덮어쓰지 않는다.
		if (!Boss->IsDead())
		{
			Capsule->SetCollisionResponseToChannel(ECC_Pawn, SavedPawnResponse);
			Move->bOrientRotationToMovement = bSavedOrientToMovement;
			Move->bUseControllerDesiredRotation = bSavedControllerDesiredRotation;
			Boss->bUseControllerRotationYaw = bSavedUseControllerYaw;
			Move->StopMovementImmediately();
		}
	}
	bChangedMovement = false;
}

void UWHGA_SkullKnight_Charge::Finish(bool bCancelled)
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, bCancelled);
}

void UWHGA_SkullKnight_Charge::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(UpdateTimer);
	bCharging = false;
	StopChargeMovement();
	bRecovering = false;
	HitActors.Reset();
	AttackTarget.Reset();
	Boss.Reset();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}