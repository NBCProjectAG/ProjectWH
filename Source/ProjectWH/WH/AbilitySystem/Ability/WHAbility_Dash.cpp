#include "WHAbility_Dash.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "AbilitySystemComponent.h"
#include "WH/Characters/WHCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimInstance.h"

UWHAbility_Dash::UWHAbility_Dash()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	// Mutual exclusion with BasicAttack/Dodge: can't dash while attacking, dodging, or already mid-dash.
	// State.Dashing / State.DashRecovery는 구간에 따라 루즈 태그로 붙인다 (SetPhaseTag)
	FGameplayTagContainer Tags = GetAssetTags();
	Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Movement.Dash"), false));
	SetAssetTags(Tags);
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dashing"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"), false));
}

FGameplayEventData UWHAbility_Dash::MakeActivationPayload(float DashYaw)
{
	FGameplayEventData Payload;
	Payload.EventTag = FGameplayTag::RequestGameplayTag(TEXT("Ability.Movement.Dash"), false);
	Payload.TargetData = MakeYawTargetData(DashYaw);
	return Payload;
}

void UWHAbility_Dash::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (!DashBeginMontage || !DashLoopMontage || !DashEndMontage)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
		return;
	}

	// 서버: 연속 대쉬 입력은 클라이언트가 누른 순간의 방향을 담은 타겟 데이터로 온다
	if (HasAuthority(&ActivationInfo) && !IsLocallyControlled())
	{
		DashTargetDataHandle = GetAbilitySystemComponentFromActorInfo()->AbilityTargetDataSetDelegate(
			Handle, ActivationInfo.GetActivationPredictionKey()).AddUObject(this, &UWHAbility_Dash::OnServerDashTargetData);
	}

	const AWHCharacter* Character = GetWHCharacterFromActorInfo();
	const float FallbackYaw = Character ? Character->GetActorRotation().Yaw : 0.0f;
	DashCount = 0;
	StartDash(TriggerEventData ? GetYawFromTargetData(TriggerEventData->TargetData, FallbackYaw) : FallbackYaw);
}

void UWHAbility_Dash::InputPressed(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo)
{
	Super::InputPressed(Handle, ActorInfo, ActivationInfo);

	// 1번째 대쉬의 End 구간에서만 다음 대쉬로 이어진다
	const AWHCharacter* Character = GetWHCharacterFromActorInfo();
	if (!Character || !IsActive() || Phase != EDashPhase::End || DashCount >= MaxDashCount)
	{
		return;
	}

	const float DashYaw = Character->GetDashInputYaw();
	if (!HasAuthority(&ActivationInfo))
	{
		UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
		FScopedPredictionWindow ScopedPrediction(ASC, true);
		ASC->ServerSetReplicatedTargetData(Handle, ActivationInfo.GetActivationPredictionKey(), MakeYawTargetData(DashYaw), FGameplayTag(), ASC->ScopedPredictionKey);
	}
	StartDash(DashYaw);
}

void UWHAbility_Dash::OnServerDashTargetData(const FGameplayAbilityTargetDataHandle& Data, FGameplayTag ApplicationTag)
{
	GetAbilitySystemComponentFromActorInfo()->ConsumeClientReplicatedTargetData(CurrentSpecHandle, CurrentActivationInfo.GetActivationPredictionKey());

	// 서버에서 아직 End 구간 전이어도(지연) 받아들인다. 횟수만 지킨다
	if (DashCount < MaxDashCount && Data.Num() > 0)
	{
		StartDash(GetYawFromTargetData(Data, 0.0f));
	}
}

void UWHAbility_Dash::StartDash(float DashYaw)
{
	++DashCount;

	// 루트 모션은 몸 정면으로 나가므로 먼저 대쉬 방향으로 돈다 (서버와 본인 클라이언트가 같은 값으로)
	if (AWHCharacter* Character = GetWHCharacterFromActorInfo())
	{
		Character->SetActorRotation(FRotator(0.0f, DashYaw, 0.0f));
	}

	// 2번째 대쉬는 처음부터 다른 입력으로 끊을 수 있다
	const bool bLocked = DashCount == 1;
	SetPhaseTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dashing"), false), bLocked);
	SetPhaseTag(FGameplayTag::RequestGameplayTag(TEXT("State.DashRecovery"), false), !bLocked);

	// Begin 애니는 제자리에서 자세를 바꾸다 끝에 몰아서 튀어나가므로, Begin·Loop 내내 같은 속도로 밀어 자세를 바꾸며 나아가게 한다
	StopForce();
	const float Duration = DashBeginMontage->GetPlayLength() / DashBeginMontage->RateScale + DashLoopMontage->GetPlayLength() / DashLoopMontage->RateScale;
	ForceTask = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(
		this, TEXT("DashForce"), FRotator(0.0f, DashYaw, 0.0f).Vector(), DashDistance / Duration, Duration,
		false, nullptr, ERootMotionFinishVelocityMode::MaintainLastRootMotionVelocity, FVector::ZeroVector, 0.0f, false);
	ForceTask->ReadyForActivation();

	PlayPhase(EDashPhase::Begin);
}

void UWHAbility_Dash::PlayPhase(EDashPhase NewPhase)
{
	Phase = NewPhase;

	// 이전 구간 태스크가 다음 몽타주에 끊긴 알림으로 어빌리티를 끝내지 않도록 먼저 정리한다
	if (PhaseTask)
	{
		PhaseTask->EndTask();
	}

	UAnimMontage* Montage = NewPhase == EDashPhase::Begin ? DashBeginMontage.Get() : NewPhase == EDashPhase::Loop ? DashLoopMontage.Get() : DashEndMontage.Get();
	PhaseTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, TEXT("DashPhaseTask"), Montage);
	if (NewPhase == EDashPhase::End)
	{
		PhaseTask->OnCompleted.AddDynamic(this, &UWHAbility_Dash::OnMontageCompleted);
	}
	else
	{
		// 블렌드 아웃이 시작되는 순간 다음 구간으로 넘어가 끊김 없이 이어진다
		PhaseTask->OnBlendOut.AddDynamic(this, &UWHAbility_Dash::OnPhaseFinished);
	}
	PhaseTask->OnInterrupted.AddDynamic(this, &UWHAbility_Dash::OnMontageInterrupted);
	PhaseTask->OnCancelled.AddDynamic(this, &UWHAbility_Dash::OnMontageInterrupted);
	bChainingPhase = true;
	PhaseTask->ReadyForActivation();
	bChainingPhase = false;
}

void UWHAbility_Dash::OnPhaseFinished()
{
	if (Phase == EDashPhase::Begin)
	{
		PlayPhase(EDashPhase::Loop);
		return;
	}

	// 착지 구간부터는 다른 행동이나 다음 대쉬로 끊을 수 있다. 이동은 End 몽타주 루트 모션이 이어받는다
	StopForce();
	SetPhaseTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dashing"), false), false);
	SetPhaseTag(FGameplayTag::RequestGameplayTag(TEXT("State.DashRecovery"), false), true);
	PlayPhase(EDashPhase::End);
}

void UWHAbility_Dash::OnMontageInterrupted()
{
	if (bChainingPhase)
	{
		return;
	}

	Super::OnMontageInterrupted();
}

void UWHAbility_Dash::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (DashTargetDataHandle.IsValid())
	{
		if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
		{
			ASC->AbilityTargetDataSetDelegate(Handle, ActivationInfo.GetActivationPredictionKey()).Remove(DashTargetDataHandle);
		}
		DashTargetDataHandle.Reset();
	}

	// 루트 모션 속도(수십 m/s)가 남으면 한참 미끄러진다. 끝까지 갔으면 제자리에 서고, 이동·점프 등으로 끊겼으면 평소 이동 속도로 깎는다
	if (const AWHCharacter* Character = GetWHCharacterFromActorInfo())
	{
		UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement();
		if (bWasCancelled)
		{
			// 블렌드 아웃 동안 남은 루트 모션이 속도를 다시 올리지 않도록, 대쉬 몽타주는 루트 모션을 끄고 짧게 섞어 끊는다
			// (공격 등 다른 몽타주가 끊은 경우엔 이미 대쉬 몽타주가 아니다)
			UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
			UAnimMontage* Current = ASC ? ASC->GetCurrentMontage() : nullptr;
			UAnimInstance* AnimInstance = ActorInfo ? ActorInfo->GetAnimInstance() : nullptr;
			if (AnimInstance && (Current == DashBeginMontage || Current == DashLoopMontage || Current == DashEndMontage))
			{
				if (FAnimMontageInstance* MontageInstance = AnimInstance->GetActiveInstanceForMontage(Current))
				{
					MontageInstance->PushDisableRootMotion();
				}
				ASC->CurrentMontageStop(0.1f);
			}
			MoveComp->Velocity = MoveComp->Velocity.GetClampedToMaxSize2D(MoveComp->GetMaxSpeed());
		}
		else
		{
			MoveComp->StopMovementImmediately();
		}
	}

	PhaseTask = nullptr;
	ForceTask = nullptr;
	SetPhaseTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dashing"), false), false);
	SetPhaseTag(FGameplayTag::RequestGameplayTag(TEXT("State.DashRecovery"), false), false);

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UWHAbility_Dash::StopForce()
{
	if (ForceTask)
	{
		ForceTask->EndTask();
		ForceTask = nullptr;
	}
}

void UWHAbility_Dash::SetPhaseTag(const FGameplayTag& Tag, bool bAdd)
{
	// 서버와 본인 클라이언트가 각자 어빌리티를 돌리므로 복제하지 않는 루즈 태그로 충분하다
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->SetLooseGameplayTagCount(Tag, bAdd ? 1 : 0);
	}
}
