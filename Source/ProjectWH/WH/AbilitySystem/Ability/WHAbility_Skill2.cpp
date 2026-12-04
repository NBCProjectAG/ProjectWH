#include "WHAbility_Skill2.h"
#include "WHTargetActor_FieldGrid.h"
#include "Abilities/Tasks/AbilityTask_WaitTargetData.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "AbilitySystemComponent.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/AbilitySystem/Component/WHAugmentComponent.h"
#include "WH/Combat/WHPersistentField.h"
#include "WH/Combat/WHTargetReticle.h"
#include "WH/Core/WHPlayerState.h"
#include "Engine/World.h"
#include "ProjectWH.h"

UWHAbility_Skill2::UWHAbility_Skill2()
{
	FGameplayTagContainer Tags = GetAssetTags();
	Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Ability.Skill2"), false));
	SetAssetTags(Tags);
	AugmentTreeTag = FGameplayTag::RequestGameplayTag(TEXT("Skill2.Tree.Persistent"), false);

	// Dodge can't cancel targeting — confirm (click) first, the ability ends right there, then dodge
	ActivationOwnedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Attacking.Locked"), false));
}

void UWHAbility_Skill2::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	// Deliberately skips UWHAbility_ProjectileSkill::ActivateAbility (montage/projectile-launch flow):
	// Skill2 doesn't throw anything, it opens a ground-targeting reticle instead.
	UGameplayAbility::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	UE_LOG(LogProjectWHGAS, Log, TEXT("Skill2::ActivateAbility: ENTER (TargetActorClass=%s, FieldClass=%s)"),
		*GetNameSafe(TargetActorClass.Get()), *GetNameSafe(FieldClass.Get()));

	// Cost/cooldown are committed on confirm (OnFieldTargetDataReady), not here, so the cooldown (and its
	// HUD mask) starts when the spot is locked in. CanActivateAbility already checked both before we got here.

	UWorld* World = GetWorld();
	if (!World || !TargetActorClass)
	{
		UE_LOG(LogProjectWHGAS, Warning, TEXT("Skill2::ActivateAbility: aborted (World=%d, TargetActorClass=%s)"), World != nullptr, *GetNameSafe(TargetActorClass.Get()));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	AWHTargetActor_FieldGrid* TargetActor = World->SpawnActor<AWHTargetActor_FieldGrid>(TargetActorClass);
	if (!TargetActor)
	{
		UE_LOG(LogProjectWHGAS, Warning, TEXT("Skill2::ActivateAbility: SpawnActor<AWHTargetActor_FieldGrid> FAILED (class=%s)"), *GetNameSafe(TargetActorClass.Get()));
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	int32 NumFields = 1;
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		NumFields = FMath::Max(1, FMath::RoundToInt(ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetProjectileCountAttribute())));
	}
	TargetActor->SetNumFields(NumFields);

	// Aim circle = the hit area of the field this tier will place
	if (const TSubclassOf<AWHPersistentField> PreviewClass = GetFieldClassToSpawn())
	{
		TargetActor->SetReticleRadius(PreviewClass->GetDefaultObject<AWHPersistentField>()->GetDefaultFieldRadius());
	}

	const APawn* Pawn = Cast<APawn>(GetAvatarActorFromActorInfo());
	if (const AWHPlayerState* WHPS = Pawn ? Pawn->GetPlayerState<AWHPlayerState>() : nullptr)
	{
		if (const TSubclassOf<AWHTargetReticle>* ReticleClass = ElementReticleClasses.Find(WHPS->GetStartingElement()))
		{
			TargetActor->SetReticleClass(*ReticleClass);
		}
	}

	UE_LOG(LogProjectWHGAS, Log, TEXT("Skill2::ActivateAbility: spawned %s, NumFields=%d, starting WaitTargetData task"),
		*TargetActor->GetName(), NumFields);

	SetSkillFace(true, false);

	if (TargetingMontage)
	{
		// No end callbacks: ConfirmMontage replaces it on confirm, and cancelling the targeting ends the ability anyway
		UAbilityTask_PlayMontageAndWait* TargetingMontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
			this, TEXT("Skill2TargetingMontage"), TargetingMontage);
		TargetingMontageTask->OnBlendOut.AddDynamic(this, &UWHAbility_Skill2::OnTargetingMontageBlendOut);
		TargetingMontageTask->ReadyForActivation();
	}

	UAbilityTask_WaitTargetData* WaitTask = UAbilityTask_WaitTargetData::WaitTargetDataUsingActor(
		this, TEXT("Skill2FieldTargeting"), EGameplayTargetingConfirmation::UserConfirmed, TargetActor);
	WaitTask->ValidData.AddDynamic(this, &UWHAbility_Skill2::OnFieldTargetDataReady);
	WaitTask->Cancelled.AddDynamic(this, &UWHAbility_Skill2::OnFieldTargetingCancelled);
	WaitTask->ReadyForActivation();

	// 조준은 본인 클라이언트가 확정해 서버로 보낸다. 그래서 자동 확정도 본인 쪽에서
	if (MaxAimSeconds > 0.f && IsLocallyControlled())
	{
		MaxAimTask = UAbilityTask_WaitDelay::WaitDelay(this, MaxAimSeconds);
		MaxAimTask->OnFinish.AddDynamic(this, &UWHAbility_Skill2::OnMaxAimTimeReached);
		MaxAimTask->ReadyForActivation();
	}
}

void UWHAbility_Skill2::OnMaxAimTimeReached()
{
	MaxAimTask = nullptr;
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->LocalInputConfirm();
	}
}

void UWHAbility_Skill2::OnFieldTargetDataReady(const FGameplayAbilityTargetDataHandle& Data)
{
	if (MaxAimTask)
	{
		MaxAimTask->EndTask();
		MaxAimTask = nullptr;
	}

	UE_LOG(LogProjectWHGAS, Log, TEXT("Skill2::OnFieldTargetDataReady: ENTER (HasAuthority=%d, TargetDataCount=%d)"),
		HasAuthority(&CurrentActivationInfo), Data.Num());

	if (!CommitAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo))
	{
		UE_LOG(LogProjectWHGAS, Warning, TEXT("Skill2::OnFieldTargetDataReady: CommitAbility FAILED (cost/cooldown blocked)"));
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	if (HasAuthority(&CurrentActivationInfo))
	{
		SpawnFieldsFromTargetData(Data);
	}

	if (ConfirmMontage)
	{
		// 장판은 이미 깔렸으니 내려찍기 동작은 전부 후딜: 이동·회피·대쉬·점프 입력이 어빌리티를 끊는다 (AWHCharacter::CancelAttackInWindow).
		// 서버와 본인 클라이언트가 각자 여기를 지나므로 복제하지 않는 루즈 태그로 충분하다
		if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
		{
			ASC->SetLooseGameplayTagCount(FGameplayTag::RequestGameplayTag(TEXT("State.AttackRecovery"), false), 1);
		}

		SetSkillFace(false, true);

		// Fields are already spawned; their ActivationDelay lines the burst up with the montage's impact frame
		UAbilityTask_PlayMontageAndWait* ConfirmMontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
			this, TEXT("Skill2ConfirmMontage"), ConfirmMontage);
		ConfirmMontageTask->OnBlendOut.AddDynamic(this, &UWHAbility_Skill2::OnConfirmMontageBlendOut);
		ConfirmMontageTask->OnCompleted.AddDynamic(this, &UWHAbility_Skill2::OnMontageCompleted);
		ConfirmMontageTask->OnInterrupted.AddDynamic(this, &UWHAbility_Skill2::OnMontageInterrupted);
		ConfirmMontageTask->OnCancelled.AddDynamic(this, &UWHAbility_Skill2::OnMontageInterrupted);
		ConfirmMontageTask->ReadyForActivation();
		return;
	}
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UWHAbility_Skill2::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->SetLooseGameplayTagCount(FGameplayTag::RequestGameplayTag(TEXT("State.AttackRecovery"), false), 0);
	}

	// 조준 취소·끊김 등 어떤 끝이든 표정을 되돌린다
	SetSkillFace(false, false);

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UWHAbility_Skill2::OnTargetingMontageBlendOut()
{
	// Only a natural end hands over to the loop; an interrupt (ConfirmMontage taking over) doesn't fire BlendOut
	if (TargetingLoopMontage)
	{
		UAbilityTask_PlayMontageAndWait* LoopTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
			this, TEXT("Skill2TargetingLoopMontage"), TargetingLoopMontage);
		LoopTask->ReadyForActivation();
	}
}

void UWHAbility_Skill2::OnConfirmMontageBlendOut()
{
	// 내려찍은 뒤 회수(전투 대기로 돌아감)가 시작되는 순간
	SetSkillFace(false, false);
}

void UWHAbility_Skill2::SetSkillFace(bool bAim, bool bSlam)
{
	AWHCharacter* Character = GetWHCharacterFromActorInfo();
	if (!Character || !Character->HasAuthority())
	{
		return;
	}
	// 끄는 쪽을 먼저: 같은 셰이프키를 쓰면 큰 값이 이기므로 두 표정이 겹치지 않게
	if (!AimFaceExpression.IsNone() && !bAim)
	{
		Character->SetFaceExpressionActive(AimFaceExpression, false);
	}
	if (!SlamFaceExpression.IsNone() && !bSlam)
	{
		Character->SetFaceExpressionActive(SlamFaceExpression, false);
	}
	if (!AimFaceExpression.IsNone() && bAim)
	{
		Character->SetFaceExpressionActive(AimFaceExpression, true);
	}
	if (!SlamFaceExpression.IsNone() && bSlam)
	{
		Character->SetFaceExpressionActive(SlamFaceExpression, true);
	}
}

void UWHAbility_Skill2::OnFieldTargetingCancelled(const FGameplayAbilityTargetDataHandle& Data)
{
	UE_LOG(LogProjectWHGAS, Log, TEXT("Skill2::OnFieldTargetingCancelled: ENTER"));
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

TSubclassOf<AWHPersistentField> UWHAbility_Skill2::GetFieldClassToSpawn() const
{
	// Tier-based field override (e.g. bigger/longer-lasting field at T2/T3), same mechanism as the
	// projectile skills' ActorOverrideClass augment.
	const AWHCharacter* Character = GetWHCharacterFromActorInfo();
	const UWHAugmentComponent* AugmentComponent = Character ? Character->GetAugmentComponent() : nullptr;
	const TSubclassOf<AActor> Override = AugmentComponent && AugmentTreeTag.IsValid() ? AugmentComponent->GetActorOverride(AugmentTreeTag) : nullptr;
	if (Override && Override->IsChildOf(AWHPersistentField::StaticClass()))
	{
		return TSubclassOf<AWHPersistentField>(Override);
	}
	return FieldClass;
}

void UWHAbility_Skill2::SpawnFieldsFromTargetData(const FGameplayAbilityTargetDataHandle& Data)
{
	const FGameplayAbilityTargetData* TargetData = Data.Get(0);
	if (!TargetData || !FieldClass)
	{
		UE_LOG(LogProjectWHGAS, Warning, TEXT("Skill2::SpawnFieldsFromTargetData: aborted (TargetData=%d, FieldClass=%s)"), TargetData != nullptr, *GetNameSafe(FieldClass.Get()));
		return;
	}

	const FTransform CenterTransform = TargetData->GetEndPointTransform();
	const FVector CenterLocation = CenterTransform.GetLocation();
	const FVector Forward = CenterTransform.GetRotation().GetForwardVector();
	const FVector Right = CenterTransform.GetRotation().GetRightVector();

	UE_LOG(LogProjectWHGAS, Log, TEXT("Skill2::SpawnFieldsFromTargetData: ENTER (CenterLocation=%s, Forward=%s)"),
		*CenterLocation.ToString(), *Forward.ToString());

	int32 NumFields = 1;
	AWHCharacter* Character = GetWHCharacterFromActorInfo();
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		NumFields = FMath::Max(1, FMath::RoundToInt(ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetProjectileCountAttribute())));
	}

	const TSubclassOf<AWHPersistentField> SpawnClass = GetFieldClassToSpawn();

	TArray<FVector> GridLocations;
	AWHTargetActor_FieldGrid::ComputeGridWorldLocations(
		NumFields, TargetActorClass->GetDefaultObject<AWHTargetActor_FieldGrid>()->GetGridSpacing(),
		CenterLocation, Forward, Right, GridLocations);

	UWorld* World = GetWorld();
	for (const FVector& Location : GridLocations)
	{
		// Deferred so the windup delay is in place before the field's BeginPlay reads it
		if (AWHPersistentField* Field = World->SpawnActorDeferred<AWHPersistentField>(
			SpawnClass, FTransform(Location), Character, Character, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Field->SetDamageEffectClass(DamageEffectClass);
			Field->SetSourceAbilityTags(GetAssetTags());
			Field->SetActivationDelay(FieldActivationDelay);
			Field->FinishSpawning(FTransform(Location));
			UE_LOG(LogProjectWHGAS, Log, TEXT("Skill2::SpawnFieldsFromTargetData: spawned %s at %s"), *Field->GetName(), *Location.ToString());
		}
		else
		{
			UE_LOG(LogProjectWHGAS, Warning, TEXT("Skill2::SpawnFieldsFromTargetData: SpawnActor FAILED (class=%s, loc=%s)"), *GetNameSafe(SpawnClass.Get()), *Location.ToString());
		}
	}
}
