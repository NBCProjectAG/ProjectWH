#include "WHAbility_Dash.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "WH/Characters/WHCharacterMovementComponent.h"
#include "AbilitySystemComponent.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Characters/WHMotionData.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimInstance.h"
#include "WH/Combat/WHCombatMessageTypes.h"
#include "WH/Core/Message/WHMessageTags.h"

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
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.HitReact"), false));

	// 점프·낙하 중에는 대쉬하지 않는다
	bBlockActivationWhileFalling = true;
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

	// 영웅 정의 없이 스폰된 캐릭터(테스트 등)는 대쉬하지 않는다. 기본 영웅 값으로 몰래 대신하지 않고 드러낸다
	const AWHCharacter* OwnerCharacter = GetWHCharacterFromActorInfo();
	Motion = OwnerCharacter ? OwnerCharacter->GetMotionData() : nullptr;
	if (!Motion)
	{
		UE_LOG(LogTemp, Warning, TEXT("[UWHAbility_Dash] %s has no MotionData (HeroData missing or not loaded). Dash skipped."), *GetNameSafe(OwnerCharacter));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (!Motion->DashLoopMontage || !Motion->DashEndMontage)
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
	if (!Character || !IsActive() || Phase != EDashPhase::End || DashCount >= MaxDashCount || Character->GetCharacterMovement()->IsFalling())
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
		// 속도감: 본인 화면만 시야각을 살짝 넓힌다
		Character->PlayDashCameraKick(Motion->DashDuration);

		if (HasAuthority(&CurrentActivationInfo))
		{
			FWHDashedMessageStruct Message;
			Message.Character = Character;
			WHMessageTags::Broadcast(Character, WHMessageTags::Combat_Dashed, Message);
		}
	}

	// 2번째 대쉬는 처음부터 다른 입력으로 끊을 수 있다
	const bool bLocked = DashCount == 1;
	SetPhaseTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dashing"), false), bLocked);
	SetPhaseTag(FGameplayTag::RequestGameplayTag(TEXT("State.DashRecovery"), false), !bLocked);

	// 누르자마자 날아가는 자세로 들어가 DashDuration 내내 같은 속도로 나아간다
	StopForce();
	ForceTask = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(
		this, TEXT("DashForce"), FRotator(0.0f, DashYaw, 0.0f).Vector(), Motion->DashDistance / Motion->DashDuration, Motion->DashDuration,
		false, nullptr, ERootMotionFinishVelocityMode::MaintainLastRootMotionVelocity, FVector::ZeroVector, 0.0f, false);
	ForceTask->ReadyForActivation();

	if (LoopTimerTask)
	{
		LoopTimerTask->EndTask();
	}
	LoopTimerTask = UAbilityTask_WaitDelay::WaitDelay(this, Motion->DashDuration);
	LoopTimerTask->OnFinish.AddDynamic(this, &UWHAbility_Dash::OnPhaseFinished);
	LoopTimerTask->ReadyForActivation();

	PlayPhase(EDashPhase::Loop);
}

void UWHAbility_Dash::PlayPhase(EDashPhase NewPhase)
{
	Phase = NewPhase;

	// 이전 구간 태스크가 다음 몽타주에 끊긴 알림으로 어빌리티를 끝내지 않도록 먼저 정리한다
	if (PhaseTask)
	{
		PhaseTask->EndTask();
	}

	// 날아가는 구간의 끝은 LoopTimerTask가 정한다. 착지는 발 닿는 지점부터 튼다
	const bool bEnd = NewPhase == EDashPhase::End;
	PhaseTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, TEXT("DashPhaseTask"), bEnd ? Motion->DashEndMontage.Get() : Motion->DashLoopMontage.Get(), 1.0f, NAME_None, true, 1.0f, bEnd ? Motion->DashEndStartTime : 0.0f);
	if (bEnd)
	{
		PhaseTask->OnCompleted.AddDynamic(this, &UWHAbility_Dash::OnMontageCompleted);
	}
	PhaseTask->OnInterrupted.AddDynamic(this, &UWHAbility_Dash::OnMontageInterrupted);
	PhaseTask->OnCancelled.AddDynamic(this, &UWHAbility_Dash::OnMontageInterrupted);
	bChainingPhase = true;
	PhaseTask->ReadyForActivation();
	bChainingPhase = false;
}

void UWHAbility_Dash::OnPhaseFinished()
{
	// 착지 구간부터는 다른 행동이나 다음 대쉬로 끊을 수 있다. 착지는 제자리라 남은 대쉬 속도를 없앤다
	// (이동 입력으로 끊기면 EndAbility가 질주 속도로 되살린다)
	LoopTimerTask = nullptr;
	StopForce();
	if (const AWHCharacter* Character = GetWHCharacterFromActorInfo())
	{
		Character->GetCharacterMovement()->StopMovementImmediately();
	}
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
			if (AnimInstance && Motion && (Current == Motion->DashLoopMontage || Current == Motion->DashEndMontage))
			{
				if (FAnimMontageInstance* MontageInstance = AnimInstance->GetActiveInstanceForMontage(Current))
				{
					MontageInstance->PushDisableRootMotion();
				}
				ASC->CurrentMontageStop(0.1f);
			}
			// 착지를 이동 입력으로 끊으면(캐릭터가 질주를 먼저 켬) 착지에서 없앤 속도를 대쉬 방향 질주 속도로 되살려 바로 이어 달린다.
			// 본인 클라가 다음 이동에 실어 보내 서버도 같은 이동에서 올린다 (여기서 바로 올리면 서버는 0이라 보정으로 깎인다)
			UWHCharacterMovementComponent* WHMove = Cast<UWHCharacterMovementComponent>(MoveComp);
			if (Phase == EDashPhase::End && WHMove && WHMove->IsSprinting() && Character->IsLocallyControlled())
			{
				WHMove->SetSprintCarry(true);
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
	LoopTimerTask = nullptr;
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
