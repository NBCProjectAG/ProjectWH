#include "WHAbility_Dodge.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "AbilitySystemComponent.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Characters/WHMotionData.h"
#include "WH/Combat/WHLockOnComponent.h"
#include "WH/Core/WHPlayerState.h"
#include "WH/Combat/WHCombatSettings.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "WH/Combat/WHCombatMessageTypes.h"
#include "WH/Core/Message/WHMessageTags.h"

UWHAbility_Dodge::UWHAbility_Dodge()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;


	// Mutual exclusion with BasicAttack/Dash: can't dodge while attacking, dashing, or already mid-dodge
	FGameplayTagContainer Tags = GetAssetTags();
	Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Movement.Dodge"), false));
	SetAssetTags(Tags);
	// State.Dodging은 회피 몽타주 동안만 루즈 태그로 붙인다 (SetDodgingTag). 뒤따르는 급정지 구간엔 없다
	// Skill1 캐스팅과 기본 공격 콤보는 회피로 끊을 수 있다. Skill2 조준만 State.Attacking.Locked로 막는다
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking.Locked"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dashing"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"), false));
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.HitReact"), false));
	CancelAbilitiesWithTag.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Skill1"), false));
	CancelAbilitiesWithTag.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Attack.Basic"), false));
}

FGameplayEventData UWHAbility_Dodge::MakeActivationPayload(float DodgeYaw)
{
	FGameplayEventData Payload;
	Payload.EventTag = FGameplayTag::RequestGameplayTag(TEXT("Ability.Movement.Dodge"), false);
	Payload.TargetData = MakeYawTargetData(DodgeYaw);
	return Payload;
}

UAnimMontage* UWHAbility_Dodge::GetDirectionalMontage(const UWHMotionData& Motion, float DodgeYaw, float BodyYaw, bool bRecover)
{
	// 몸 기준 각도: 0 = 앞, +90 = 오른쪽, ±180 = 뒤
	const float Relative = FRotator::NormalizeAxis(DodgeYaw - BodyYaw);
	if (FMath::Abs(Relative) <= 45.0f)
	{
		return bRecover ? Motion.DodgeForwardRecoverMontage : Motion.DodgeForwardMontage;
	}
	if (FMath::Abs(Relative) >= 135.0f)
	{
		return bRecover ? Motion.DodgeBackwardRecoverMontage : Motion.DodgeBackwardMontage;
	}
	if (Relative > 0.0f)
	{
		return bRecover ? Motion.DodgeRightRecoverMontage : Motion.DodgeRightMontage;
	}
	return bRecover ? Motion.DodgeLeftRecoverMontage : Motion.DodgeLeftMontage;
}

UAnimMontage* UWHAbility_Dodge::GetRollMontage(const UWHMotionData& Motion, float DodgeYaw, float BodyYaw)
{
	// 몸 기준 각도: 0 = 앞, +90 = 오른쪽, ±180 = 뒤. 정뒤 구르기는 없어 뒤쪽은 왼뒤·오른뒤로 나눈다
	const float Relative = FRotator::NormalizeAxis(DodgeYaw - BodyYaw);
	if (FMath::Abs(Relative) <= 45.0f)
	{
		return Motion.RollForwardMontage;
	}
	if (FMath::Abs(Relative) < 135.0f)
	{
		return Relative > 0.0f ? Motion.RollRightMontage : Motion.RollLeftMontage;
	}
	return Relative > 0.0f ? Motion.RollBackRightMontage : Motion.RollBackLeftMontage;
}

void UWHAbility_Dodge::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	// 영웅 정의 없이 스폰된 캐릭터(테스트 등)는 회피하지 않는다. 기본 영웅 값으로 몰래 대신하지 않고 드러낸다
	AWHCharacter* Character = GetWHCharacterFromActorInfo();
	const UWHMotionData* Motion = Character ? Character->GetMotionData() : nullptr;
	if (!Motion)
	{
		UE_LOG(LogTemp, Warning, TEXT("[UWHAbility_Dodge] %s has no MotionData (HeroData missing or not loaded). Dodge skipped."), *GetNameSafe(Character));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	SetDodgingTag(true);

	// Perfect Dodge: the character tells us when damage is blocked during this dodge (once per dodge)
	const FGameplayTag AttackDodgedTag = GetDefault<UWHCombatSettings>()->AttackDodgedEventTag;
	if (HasAuthority(&ActivationInfo) && AttackDodgedTag.IsValid())
	{
		UAbilityTask_WaitGameplayEvent* DodgedTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, AttackDodgedTag, nullptr, true);
		DodgedTask->EventReceived.AddDynamic(this, &UWHAbility_Dodge::OnAttackDodged);
		DodgedTask->ReadyForActivation();
	}

	// 방향 데이터가 없으면 뒤로 피한다 (이동 입력 없이 누른 것과 같다). 루트 모션 중엔 몸이 돌지 않는다
	const float BodyYaw = Character->GetActorRotation().Yaw;
	const float DodgeYaw = TriggerEventData ? GetYawFromTargetData(TriggerEventData->TargetData, BodyYaw + 180.0f) : BodyYaw + 180.0f;
	// 락온 중엔 대상을 본 채 구른다 (서버는 본인 클라가 보낸 대상으로 같은 판단)
	const UWHLockOnComponent* LockOn = Character->GetLockOnComponent();
	const bool bRoll = LockOn && LockOn->IsLockedOn();
	UAnimMontage* MontageToPlay = bRoll ? GetRollMontage(*Motion, DodgeYaw, BodyYaw) : GetDirectionalMontage(*Motion, DodgeYaw, BodyYaw, false);
	RecoverMontage = bRoll ? nullptr : GetDirectionalMontage(*Motion, DodgeYaw, BodyYaw, true);

	if (MontageToPlay)
	{
		MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
			this,
			TEXT("DodgeMontageTask"),
			MontageToPlay
		);
		if (RecoverMontage)
		{
			MontageTask->OnBlendOut.AddDynamic(this, &UWHAbility_Dodge::OnDodgeBlendOut);
		}
		else
		{
			MontageTask->OnCompleted.AddDynamic(this, &UWHAbility_Dodge::OnMontageCompleted);
		}
		MontageTask->OnInterrupted.AddDynamic(this, &UWHAbility_Dodge::OnMontageInterrupted);
		MontageTask->OnCancelled.AddDynamic(this, &UWHAbility_Dodge::OnMontageInterrupted);
		MontageTask->ReadyForActivation();

		// The owning client decides the run exit; EndAbility replicates it to the server
		if (ActorInfo->IsLocallyControlled())
		{
			Character->GetWorldTimerManager().SetTimer(
				RunExitTimerHandle, this, &UWHAbility_Dodge::CheckRunExit, 1.0f / 30.0f, true, bRoll ? Motion->RollRunExitStartTime : Motion->RunExitStartTime);
		}
	}
	else
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UWHAbility_Dodge::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (AWHCharacter* Character = GetWHCharacterFromActorInfo())
	{
		Character->GetWorldTimerManager().ClearTimer(RunExitTimerHandle);
	}

	MontageTask = nullptr;
	RecoverMontage = nullptr;
	SetDodgingTag(false);
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UWHAbility_Dodge::CheckRunExit()
{
	AWHCharacter* Character = GetWHCharacterFromActorInfo();
	const UWHMotionData* Motion = Character ? Character->GetMotionData() : nullptr;
	if (!Motion || Character->GetCharacterMovement()->GetCurrentAcceleration().IsNearlyZero())
	{
		return;
	}

	// Stop with our own blend first; ending the ability alone would use the montage's default blend-out
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->CurrentMontageStop(Motion->RunExitBlendTime);
	}
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UWHAbility_Dodge::OnDodgeBlendOut()
{
	// 대시 클립은 몸이 아직 달리는 자세로 끝난다. 팩이 짝으로 만든 급정지(첫 프레임 = 대시 끝)로 끊김 없이 이어 대기 자세까지 간다.
	// 무적·행동 잠금은 원래 회피 길이에서 끝낸다
	SetDodgingTag(false);

	// 끝난 회피 몽타주의 늦은 종료·중단 알림이 급정지 도중 어빌리티를 끝내지 않도록 먼저 떼어 낸다
	if (MontageTask)
	{
		MontageTask->OnBlendOut.RemoveAll(this);
		MontageTask->OnInterrupted.RemoveAll(this);
		MontageTask->OnCancelled.RemoveAll(this);
		MontageTask->EndTask();
	}

	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, TEXT("DodgeRecoverTask"), RecoverMontage);
	MontageTask->OnCompleted.AddDynamic(this, &UWHAbility_Dodge::OnMontageCompleted);
	MontageTask->OnInterrupted.AddDynamic(this, &UWHAbility_Dodge::OnMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &UWHAbility_Dodge::OnMontageInterrupted);
	MontageTask->ReadyForActivation();
}

void UWHAbility_Dodge::SetDodgingTag(bool bAdd)
{
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->SetLooseGameplayTagCount(FGameplayTag::RequestGameplayTag(TEXT("State.Dodging"), false), bAdd ? 1 : 0);
	}
}

void UWHAbility_Dodge::OnAttackDodged(FGameplayEventData Payload)
{
	ApplyPerfectDodgeReward();
}

void UWHAbility_Dodge::ApplyPerfectDodgeReward()
{
	UE_LOG(LogTemp, Verbose, TEXT("[UWHAbility_Dodge] Perfect dodge triggered"));

	if (HasAuthority(&CurrentActivationInfo))
	{
		const APawn* Pawn = Cast<APawn>(GetAvatarActorFromActorInfo());
		if (AWHPlayerState* WHPS = Pawn ? Pawn->GetPlayerState<AWHPlayerState>() : nullptr)
		{
			WHPS->AddStat(EWHStatType::PerfectDodges);
		}

		FWHPerfectDodgedMessageStruct Message;
		Message.Character = GetAvatarActorFromActorInfo();
		WHMessageTags::Broadcast(Message.Character, WHMessageTags::Combat_PerfectDodged, Message);
	}

	// Apply random stat boost buff if server
	if (HasAuthority(&CurrentActivationInfo) && PerfectDodgeBuffClass)
	{
		if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
		{
			FGameplayEffectSpecHandle BuffSpec = MakeOutgoingGameplayEffectSpec(PerfectDodgeBuffClass);
			if (BuffSpec.IsValid())
			{
				ASC->ApplyGameplayEffectSpecToSelf(*BuffSpec.Data.Get());
			}
		}
	}
}
