#include "WHAbility_BasicAttack.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Core/WHPlayerState.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/Combat/WHLockOnComponent.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "ProjectWH.h"

UWHAbility_BasicAttack::UWHAbility_BasicAttack()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	ParryTelegraphTag = FGameplayTag::RequestGameplayTag(TEXT("State.Monster.Telegraph.Parryable"), false);

	// Mutual exclusion with Dash/Dodge: can't attack while dashing, dodging, or already mid-attack
	FGameplayTagContainer Tags = GetAssetTags();
	Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Attack.Basic"), false));
	SetAssetTags(Tags);
	// 콤보 전체를 회피로 끊을 수 있도록 .Locked가 아닌 State.Attacking만 붙인다 (Dodge가 Ability.Attack.Basic을 취소)
	ActivationOwnedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dashing"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.HitReact"), false));

	bBlockActivationWhileFalling = true;
}

void UWHAbility_BasicAttack::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	// Check resource cost and cooldown
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 근접/원거리는 1타에서 정하고 콤보 끝까지 유지한다. 누른 클라이언트가 정한 값(발동 이벤트 데이터)을 쓰되,
	// 서버는 근접 주장을 사거리+여유 안에 적이 있을 때만 받아들인다.
	AWHCharacter* Character = GetWHCharacterFromActorInfo();
	FHitResult MeleeHit;
	int32 ClaimedResumeStep = 0;
	if (TriggerEventData && TriggerEventData->TargetData.Num() > 0 && Character)
	{
		Character->SetAttackFacingYaw(GetYawFromTargetData(TriggerEventData->TargetData, Character->GetAttackFacingYaw()));
		const int32 Magnitude = FMath::RoundToInt(TriggerEventData->EventMagnitude);
		const bool bClaimedMelee = (Magnitude % 2) == 1;
		ClaimedResumeStep = Magnitude / 2;
		const bool bValidate = HasAuthority(&ActivationInfo) && !IsLocallyControlled();
		bIsMeleeAttack = bClaimedMelee && (!bValidate || FindMeleeTarget(Character, MeleeHit, MeleeTriggerRange + MeleeValidationTolerance));
	}
	else
	{
		bIsMeleeAttack = FindMeleeTarget(Character, MeleeHit, MeleeTriggerRange);
	}
	bAttackPerformed = false;

	// 후딜에서 끊긴 콤보 이어가기: 누른 클라이언트가 정한 타를 서버도 쓰되, 서버가 기억한 이어갈 타와 같을 때만 받는다
	// (마감 시각은 지연이 있으니 서버는 보지 않는다)
	const bool bRemoteServer = HasAuthority(&ActivationInfo) && !IsLocallyControlled();
	const int32 ResumeStep = bRemoteServer
		? ((ClaimedResumeStep > 0 && ClaimedResumeStep == ResumeComboIndex && bResumeMelee == bIsMeleeAttack && ResumeDeadline >= 0.f) ? ClaimedResumeStep : 0)
		: GetResumeComboStep(bIsMeleeAttack);
	ResumeDeadline = -1.f;
	ComboIndex = GetComboMontages().IsValidIndex(ResumeStep) && GetComboMontages()[ResumeStep] ? ResumeStep : 0;

	UE_LOG(LogProjectWHGAS, Log, TEXT("BasicAttack::ActivateAbility: bIsMelee=%d step=%d"), bIsMeleeAttack, ComboIndex);

	if (GetComboMontages().IsEmpty() || !GetComboMontages()[0])
	{
		// No montage configured yet: stand in for its windup so the body still turns before the attack
		UAbilityTask_WaitDelay* WindupTask = UAbilityTask_WaitDelay::WaitDelay(this, NoMontageWindupSeconds);
		WindupTask->OnFinish.AddDynamic(this, &UWHAbility_BasicAttack::OnNoMontageWindupFinished);
		WindupTask->ReadyForActivation();
		return;
	}

	// 서버: 다음 타 입력은 클라이언트가 누른 순간의 방향을 담은 타겟 데이터로 온다
	if (HasAuthority(&ActivationInfo) && !IsLocallyControlled())
	{
		ComboTargetDataHandle = GetAbilitySystemComponentFromActorInfo()->AbilityTargetDataSetDelegate(
			Handle, ActivationInfo.GetActivationPredictionKey()).AddUObject(this, &UWHAbility_BasicAttack::OnServerComboTargetData);
	}

	// The attack lands on the montage's notify frame, after the windup in which the body finishes turning
	const FGameplayTag AttackEventTag = FGameplayTag::RequestGameplayTag(
		bIsMeleeAttack ? TEXT("Event.Ability.MeleeHit") : TEXT("Event.Ability.LaunchProjectile"), false);
	UAbilityTask_WaitGameplayEvent* WaitAttackTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, AttackEventTag);
	WaitAttackTask->EventReceived.AddDynamic(this, &UWHAbility_BasicAttack::OnAttackEvent);
	WaitAttackTask->ReadyForActivation();

	UAbilityTask_WaitGameplayEvent* WaitWindowTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(
		this, FGameplayTag::RequestGameplayTag(TEXT("Event.Ability.ComboWindow"), false));
	WaitWindowTask->EventReceived.AddDynamic(this, &UWHAbility_BasicAttack::OnComboWindowEvent);
	WaitWindowTask->ReadyForActivation();

	UAbilityTask_WaitGameplayEvent* WaitMoveCancelTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(
		this, FGameplayTag::RequestGameplayTag(TEXT("Event.Ability.MoveCancelWindow"), false));
	WaitMoveCancelTask->EventReceived.AddDynamic(this, &UWHAbility_BasicAttack::OnMoveCancelWindowEvent);
	WaitMoveCancelTask->ReadyForActivation();

	UAbilityTask_WaitGameplayEvent* WaitSkillCancelTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(
		this, FGameplayTag::RequestGameplayTag(TEXT("Event.Ability.SkillCancelWindow"), false));
	WaitSkillCancelTask->EventReceived.AddDynamic(this, &UWHAbility_BasicAttack::OnSkillCancelWindowEvent);
	WaitSkillCancelTask->ReadyForActivation();

	// 이어가는 원거리 타도 콤보 안에서처럼 이전 발 시작부터 최소 간격을 지킨다
	const float ResumeRemaining = (ComboIndex > 0 && !bIsMeleeAttack)
		? RangedComboInterval - (GetWorld()->GetTimeSeconds() - ResumeStepStartTime) : 0.f;
	if (ResumeRemaining > 0.f)
	{
		UAbilityTask_WaitDelay* ResumeTask = UAbilityTask_WaitDelay::WaitDelay(this, ResumeRemaining);
		ResumeTask->OnFinish.AddDynamic(this, &UWHAbility_BasicAttack::OnResumeIntervalFinished);
		ResumeTask->ReadyForActivation();
		return;
	}

	PlayComboStep();
}

void UWHAbility_BasicAttack::OnResumeIntervalFinished()
{
	PlayComboStep();
}

int32 UWHAbility_BasicAttack::GetResumeComboStep(bool bMelee) const
{
	const UWorld* World = GetWorld();
	return (World && ResumeDeadline >= 0.f && World->GetTimeSeconds() <= ResumeDeadline && bResumeMelee == bMelee)
		? ResumeComboIndex : 0;
}

void UWHAbility_BasicAttack::PlayComboStep()
{
	bAttackPerformed = false;
	bComboWindowOpen = false;
	bComboInputBuffered = false;
	ClearWindowTags();
	ComboStepStartTime = GetWorld()->GetTimeSeconds();

	// 근접 콤보는 카메라를 계속 따라 돌지 않고, 타마다 누른 순간의 방향으로 돈 뒤 루트 모션으로 전진한다 (서버 오차 허용 합계도 타마다 초기화)
	if (bIsMeleeAttack)
	{
		if (AWHCharacter* Character = GetWHCharacterFromActorInfo())
		{
			Character->SetMeleeFacing(true);
		}
	}

	// 이전 타 태스크가 끊긴 몽타주 알림으로 어빌리티를 끝내지 않도록 먼저 정리한다
	if (ComboMontageTask)
	{
		ComboMontageTask->EndTask();
	}

	ComboMontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, TEXT("BasicAttackMontageTask"), GetComboMontages()[ComboIndex]);
	ComboMontageTask->OnCompleted.AddDynamic(this, &UWHAbility_BasicAttack::OnMontageCompleted);
	ComboMontageTask->OnInterrupted.AddDynamic(this, &UWHAbility_BasicAttack::OnMontageInterrupted);
	ComboMontageTask->OnCancelled.AddDynamic(this, &UWHAbility_BasicAttack::OnMontageInterrupted);
	bChainingCombo = true;
	ComboMontageTask->ReadyForActivation();
	bChainingCombo = false;
}

FGameplayEventData UWHAbility_BasicAttack::MakeActivationPayload(float FacingYaw, bool bMelee, int32 ResumeStep)
{
	FGameplayEventData Payload;
	Payload.EventTag = FGameplayTag::RequestGameplayTag(TEXT("Ability.Attack.Basic"), false);
	Payload.EventMagnitude = (bMelee ? 1.0f : 0.0f) + 2.0f * FMath::Max(ResumeStep, 0);
	Payload.TargetData = MakeYawTargetData(FacingYaw);
	return Payload;
}

void UWHAbility_BasicAttack::InputPressed(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo)
{
	Super::InputPressed(Handle, ActorInfo, ActivationInfo);

	const AWHCharacter* Character = GetWHCharacterFromActorInfo();
	if (!Character || !IsActive())
	{
		return;
	}

	// 누른 순간의 방향(캐릭터가 입력에서 정함)을 예측 키와 함께 서버로 보내고, 로컬은 바로 처리한다
	const float FacingYaw = Character->GetAttackFacingYaw();
	if (!HasAuthority(&ActivationInfo))
	{
		UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
		FScopedPredictionWindow ScopedPrediction(ASC, true);
		ASC->ServerSetReplicatedTargetData(Handle, ActivationInfo.GetActivationPredictionKey(), MakeYawTargetData(FacingYaw), FGameplayTag(), ASC->ScopedPredictionKey);
	}
	HandleComboInput(FacingYaw);
}

void UWHAbility_BasicAttack::OnServerComboTargetData(const FGameplayAbilityTargetDataHandle& Data, FGameplayTag ApplicationTag)
{
	GetAbilitySystemComponentFromActorInfo()->ConsumeClientReplicatedTargetData(CurrentSpecHandle, CurrentActivationInfo.GetActivationPredictionKey());
	if (Data.Num() > 0)
	{
		HandleComboInput(GetYawFromTargetData(Data, 0.0f));
	}
}

void UWHAbility_BasicAttack::HandleComboInput(float FacingYaw)
{
	// 마지막 타는 다음 입력을 받지 않는다
	if (!GetComboMontages().IsValidIndex(ComboIndex + 1) || !GetComboMontages()[ComboIndex + 1])
	{
		return;
	}

	if (AWHCharacter* Character = GetWHCharacterFromActorInfo())
	{
		Character->SetAttackFacingYaw(FacingYaw);
	}

	UE_LOG(LogProjectWHGAS, Log, TEXT("BasicAttack[%s]: combo input step=%d window=%d"),
		HasAuthority(&CurrentActivationInfo) ? TEXT("Server") : TEXT("Client"), ComboIndex, bComboWindowOpen);

	if (bComboWindowOpen)
	{
		AdvanceCombo();
	}
	else
	{
		bComboInputBuffered = true;
	}
}

void UWHAbility_BasicAttack::OnComboWindowEvent(FGameplayEventData Payload)
{
	UE_LOG(LogProjectWHGAS, Log, TEXT("BasicAttack[%s]: combo window step=%d buffered=%d"),
		HasAuthority(&CurrentActivationInfo) ? TEXT("Server") : TEXT("Client"), ComboIndex, bComboInputBuffered);

	// 원거리는 발 사이 최소 간격이 지나야 창을 연다
	const float Remaining = bIsMeleeAttack ? 0.f : RangedComboInterval - (GetWorld()->GetTimeSeconds() - ComboStepStartTime);
	if (Remaining > 0.f)
	{
		UAbilityTask_WaitDelay* IntervalTask = UAbilityTask_WaitDelay::WaitDelay(this, Remaining);
		IntervalTask->OnFinish.AddDynamic(this, &UWHAbility_BasicAttack::OpenComboWindow);
		IntervalTask->ReadyForActivation();
		return;
	}

	OpenComboWindow();
}

void UWHAbility_BasicAttack::OpenComboWindow()
{
	bComboWindowOpen = true;
	if (bComboInputBuffered)
	{
		AdvanceCombo();
	}
}

void UWHAbility_BasicAttack::OnMoveCancelWindowEvent(FGameplayEventData Payload)
{
	SetWindowTag(TEXT("State.AttackRecovery"), true);
}

void UWHAbility_BasicAttack::OnSkillCancelWindowEvent(FGameplayEventData Payload)
{
	SetWindowTag(TEXT("State.AttackCancel.Skill"), true);
}

void UWHAbility_BasicAttack::SetWindowTag(const TCHAR* TagName, bool bAdd)
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (!ASC)
	{
		return;
	}

	// 후딜(이동으로 끊기)은 서버가 붙여 본인 클라이언트로 복제한다. 클라이언트가 먼저 끊으면 서버가 공격하기 전에 같이 끊겨
	// 공격이 씹히고, 이어갈 타도 서버와 어긋난다. 나머지 구간 태그는 서버와 본인 클라이언트가 각자 붙인다
	const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(TagName, false);
	if (Tag == FGameplayTag::RequestGameplayTag(TEXT("State.AttackRecovery"), false))
	{
		if (HasAuthority(&CurrentActivationInfo))
		{
			ASC->SetLooseGameplayTagCount(Tag, bAdd ? 1 : 0, EGameplayTagReplicationState::TagOnly);
		}
		return;
	}
	ASC->SetLooseGameplayTagCount(Tag, bAdd ? 1 : 0);
}

void UWHAbility_BasicAttack::ClearWindowTags()
{
	SetWindowTag(TEXT("State.AttackRecovery"), false);
	SetWindowTag(TEXT("State.AttackCancel.Skill"), false);
}

void UWHAbility_BasicAttack::AdvanceCombo()
{
	if (!GetComboMontages().IsValidIndex(ComboIndex + 1) || !GetComboMontages()[ComboIndex + 1])
	{
		return;
	}

	++ComboIndex;
	UE_LOG(LogProjectWHGAS, Log, TEXT("BasicAttack[%s]: combo advance -> step=%d"),
		HasAuthority(&CurrentActivationInfo) ? TEXT("Server") : TEXT("Client"), ComboIndex);
	PlayComboStep();
}

void UWHAbility_BasicAttack::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	UE_LOG(LogProjectWHGAS, Log, TEXT("BasicAttack[%s]: end step=%d cancelled=%d"),
		HasAuthority(&ActivationInfo) ? TEXT("Server") : TEXT("Client"), ComboIndex, bWasCancelled);

	if (ComboTargetDataHandle.IsValid())
	{
		if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
		{
			ASC->AbilityTargetDataSetDelegate(Handle, ActivationInfo.GetActivationPredictionKey()).Remove(ComboTargetDataHandle);
		}
		ComboTargetDataHandle.Reset();
	}

	// 후딜에서 끊겼으면 다음 타를 기억해 두고, 곧 다시 누르면 거기서 이어간다 (마지막 타 뒤엔 처음부터)
	const int32 NextStep = ComboIndex + 1;
	if (bWasCancelled && bAttackPerformed && GetComboMontages().IsValidIndex(NextStep) && GetComboMontages()[NextStep])
	{
		ResumeComboIndex = NextStep;
		bResumeMelee = bIsMeleeAttack;
		ResumeStepStartTime = ComboStepStartTime;
		ResumeDeadline = GetWorld()->GetTimeSeconds() + ComboResumeSeconds;
	}
	else
	{
		ResumeDeadline = -1.f;
	}

	ClearWindowTags();

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UWHAbility_BasicAttack::OnMontageInterrupted()
{
	if (bChainingCombo)
	{
		return;
	}

	Super::OnMontageInterrupted();
}

void UWHAbility_BasicAttack::OnAttackEvent(FGameplayEventData Payload)
{
	PerformAttack();
}

void UWHAbility_BasicAttack::OnNoMontageWindupFinished()
{
	PerformAttack();
	// Not replicated: the server starts a little later, and a replicated end from the client would
	// cut the server's own windup short before it spawns the projectile. Each side ends itself.
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, false, false);
}

void UWHAbility_BasicAttack::PerformAttack()
{
	if (bAttackPerformed)
	{
		return;
	}
	bAttackPerformed = true;

	if (!bIsMeleeAttack)
	{
		PerformRangedAttack();
		return;
	}

	// The target may have moved during the windup; a miss here is a whiff
	FHitResult MeleeHit;
	if (CheckMeleeTarget(MeleeHit))
	{
		PerformMeleeAttack(MeleeHit);
	}
}

void UWHAbility_BasicAttack::OnMontageCompleted()
{
	if (!bAttackPerformed)
	{
		UE_LOG(LogProjectWHGAS, Warning, TEXT("BasicAttack: montage %s finished without an attack notify (%s) — add a WHAnimNotify_SendGameplayEvent to it"),
			*GetNameSafe(GetComboMontages().IsValidIndex(ComboIndex) ? GetComboMontages()[ComboIndex].Get() : nullptr),
			bIsMeleeAttack ? TEXT("Event.Ability.MeleeHit") : TEXT("Event.Ability.LaunchProjectile"));
	}

	Super::OnMontageCompleted();
}

bool UWHAbility_BasicAttack::CheckMeleeTarget(FHitResult& OutHitResult) const
{
	return FindMeleeTarget(GetWHCharacterFromActorInfo(), OutHitResult, MeleeRange);
}

bool UWHAbility_BasicAttack::FindMeleeTarget(const AWHCharacter* Character, FHitResult& OutHitResult, float Range) const
{
	if (!Character)
	{
		return false;
	}

	UWorld* World = Character->GetWorld();
	if (!World)
	{
		return false;
	}

	// 누른 순간의 조준 방향(본인 클라이언트가 정해 서버로 보낸 값)으로 판정해 양쪽 결과를 맞춘다
	const FVector Start = Character->GetActorLocation();
	const FVector Forward = FRotator(0.0f, Character->GetAttackFacingYaw(), 0.0f).Vector();
	const FVector End = Start + (Forward * Range);

	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(Character);
	QueryParams.bTraceComplex = false;

	const FCollisionShape SphereShape = FCollisionShape::MakeSphere(MeleeRadius);

	// 근접은 살아 있는 몬스터에게만: 폰을 전부 훑고 가까운 순서대로 첫 몬스터를 고른다 (아군·상자 등은 건너뜀)
	TArray<FHitResult> Hits;
	World->SweepMultiByObjectType(
		Hits,
		Start,
		End,
		FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn),
		SphereShape,
		QueryParams
	);

	for (const FHitResult& Hit : Hits)
	{
		if (UWHLockOnComponent::IsLockableActor(Hit.GetActor()))
		{
			OutHitResult = Hit;
			return true;
		}
	}
	return false;
}

void UWHAbility_BasicAttack::PerformMeleeAttack(const FHitResult& HitResult)
{
	AActor* TargetActor = HitResult.GetActor();
	if (!TargetActor)
	{
		return;
	}

	UE_LOG(LogTemp, Verbose, TEXT("[UWHAbility_BasicAttack] Melee attack hit: %s"), *TargetActor->GetName());

	// Check for Parry Counter window on target
	if (UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(TargetActor))
	{
		const FGameplayTag CheckTag = FWHCombatStatics::ResolveTag(ParryTelegraphTag, TEXT("State.Monster.Telegraph.Parryable"));

		FGameplayEffectSpecHandle StaggerSpec;
		if (HasAuthority(&CurrentActivationInfo) && StaggerEffectClass)
		{
			StaggerSpec = MakeOutgoingGameplayEffectSpec(StaggerEffectClass);
		}
		if (FWHCombatStatics::TryApplyParryStagger(TargetASC, CheckTag, StaggerSpec, TargetActor) && HasAuthority(&CurrentActivationInfo))
		{
			const APawn* Pawn = Cast<APawn>(GetAvatarActorFromActorInfo());
			if (AWHPlayerState* WHPS = Pawn ? Pawn->GetPlayerState<AWHPlayerState>() : nullptr)
			{
				WHPS->AddStat(EWHStatType::ParriesSucceeded);
			}
		}
	}

	// Apply melee physical damage
	const FGameplayTag MeleeTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Damage.Melee"), false);
	ApplyDamageToTarget(TargetActor, MeleeTag);
}

void UWHAbility_BasicAttack::PerformRangedAttack()
{
	UE_LOG(LogTemp, Verbose, TEXT("[UWHAbility_BasicAttack] Ranged magic energy bolt fired"));

	// Fan spread + ProjectileCount handled by the shared helper so the augment tree's projectile
	// count buff applies to basic attack the same way it does to Skill1/Skill2.
	TSubclassOf<AWHProjectile> ClassToSpawn = ProjectileClass;
	const APawn* Pawn = Cast<APawn>(GetAvatarActorFromActorInfo());
	if (const AWHPlayerState* WHPS = Pawn ? Pawn->GetPlayerState<AWHPlayerState>() : nullptr)
	{
		if (const TSubclassOf<AWHProjectile>* ElementClass = ElementProjectileClasses.Find(WHPS->GetStartingElement()))
		{
			ClassToSpawn = *ElementClass;
		}
	}
	SpawnFannedProjectiles(ClassToSpawn, DamageEffectClass, StaggerEffectClass, GetAssetTags());
}

void UWHAbility_BasicAttack::ApplyDamageToTarget(AActor* TargetActor, const FGameplayTag& DamageTypeTag)
{
	// In dedicated server multiplayer, server applies damage to prevent duplicate execution from prediction
	if (!HasAuthority(&CurrentActivationInfo) || !DamageEffectClass || !TargetActor)
	{
		return;
	}

	if (UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(TargetActor))
	{
		// Invulnerable targets (e.g. mid-dodge) take no damage
		if (FWHCombatStatics::IsInvulnerable(TargetASC))
		{
			return;
		}

		FGameplayEffectSpecHandle DamageSpec = MakeOutgoingGameplayEffectSpec(DamageEffectClass);
		if (DamageSpec.IsValid())
		{
			if (DamageTypeTag.IsValid())
			{
				DamageSpec.Data->AddDynamicAssetTag(DamageTypeTag);
			}
			const FName StepDamageId = MeleeComboDamageIds.IsValidIndex(ComboIndex) && !MeleeComboDamageIds[ComboIndex].IsNone()
				? MeleeComboDamageIds[ComboIndex] : MeleeDamageId;
			FWHCombatStatics::StampDamageRow(*DamageSpec.Data.Get(), StepDamageId, GetAvatarActorFromActorInfo());
			TargetASC->ApplyGameplayEffectSpecToSelf(*DamageSpec.Data.Get());
		}
	}
}
