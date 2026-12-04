#include "WHGameplayAbility.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Core/WHPlayerController.h"
#include "WH/AbilitySystem/Component/WHAbilitySystemComponent.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Combat/WHProjectile.h"
#include "Components/SphereComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "ProjectWH.h"

namespace
{
	// Total angular width of the fan spread when ProjectileCount > 1. Individual projectiles are
	// spaced evenly within this fixed width regardless of count, so more projectiles means a
	// denser fan, not a wider one.
	constexpr float ProjectileFanSpreadDegrees = 30.f;
}

UWHGameplayAbility::UWHGameplayAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;

	// Dead characters cannot activate any WH ability (BP subclasses may still add their own blocked tags)
	ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"), false));
}

AWHCharacter* UWHGameplayAbility::GetWHCharacterFromActorInfo() const
{
	return CurrentActorInfo ? Cast<AWHCharacter>(CurrentActorInfo->AvatarActor.Get()) : nullptr;
}

AWHPlayerController* UWHGameplayAbility::GetWHPlayerControllerFromActorInfo() const
{
	return CurrentActorInfo ? Cast<AWHPlayerController>(CurrentActorInfo->PlayerController.Get()) : nullptr;
}

UWHAbilitySystemComponent* UWHGameplayAbility::GetWHAbilitySystemComponentFromActorInfo() const
{
	return CurrentActorInfo ? Cast<UWHAbilitySystemComponent>(CurrentActorInfo->AbilitySystemComponent.Get()) : nullptr;
}

bool UWHGameplayAbility::CanActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	if (bBlockActivationWhileFalling && ActorInfo)
	{
		const UCharacterMovementComponent* MoveComp = Cast<UCharacterMovementComponent>(ActorInfo->MovementComponent.Get());
		if (MoveComp && MoveComp->IsFalling())
		{
			return false;
		}
	}

	return Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags);
}

FGameplayAbilityTargetDataHandle UWHGameplayAbility::MakeYawTargetData(float Yaw)
{
	FGameplayAbilityTargetData_LocationInfo* Data = new FGameplayAbilityTargetData_LocationInfo();
	Data->TargetLocation.LocationType = EGameplayAbilityTargetingLocationType::LiteralTransform;
	Data->TargetLocation.LiteralTransform = FTransform(FRotator(0.0f, Yaw, 0.0f));
	return FGameplayAbilityTargetDataHandle(Data);
}

float UWHGameplayAbility::GetYawFromTargetData(const FGameplayAbilityTargetDataHandle& Data, float Fallback)
{
	return Data.Num() > 0 && Data.Get(0) ? Data.Get(0)->GetEndPointTransform().Rotator().Yaw : Fallback;
}

bool UWHGameplayAbility::ComputeProjectileSpawnTransform(
	FVector& OutSpawnLocation,
	FRotator& OutSpawnRotation,
	float ForwardOffset,
	float UpOffset) const
{
	AWHCharacter* Character = GetWHCharacterFromActorInfo();
	if (!Character || !Character->GetWorld())
	{
		return false;
	}

	// 수평 공격 방향으로 몸 앞에 만들고, 그 자리에서 다시 공격 방향(락온 대상이면 높이 포함)으로 쏜다
	const FVector AimForward = Character->GetAttackAimDirection(Character->GetActorLocation()).GetSafeNormal2D();
	OutSpawnLocation = Character->GetActorLocation() + (AimForward * ForwardOffset) + FVector(0.0f, 0.0f, UpOffset);
	OutSpawnRotation = Character->GetAttackAimDirection(OutSpawnLocation).Rotation();

	return true;
}

void UWHGameplayAbility::SpawnFannedProjectiles(
	TSubclassOf<AWHProjectile> ProjectileClassToSpawn,
	TSubclassOf<UGameplayEffect> DamageEffectClass,
	TSubclassOf<UGameplayEffect> StaggerEffectClass,
	const FGameplayTagContainer& InSourceAbilityTags)
{
	UE_LOG(LogProjectWHGAS, Log, TEXT("SpawnFannedProjectiles: ENTER (HasAuthority=%d, Class=%s)"),
		HasAuthority(&CurrentActivationInfo), *GetNameSafe(ProjectileClassToSpawn.Get()));

	if (!HasAuthority(&CurrentActivationInfo) || !ProjectileClassToSpawn)
	{
		UE_LOG(LogProjectWHGAS, Warning, TEXT("SpawnFannedProjectiles: aborted (no authority or null ProjectileClass)"));
		return;
	}

	AWHCharacter* Character = GetWHCharacterFromActorInfo();
	UWorld* World = Character ? Character->GetWorld() : nullptr;

	FVector SpawnLocation;
	FRotator SpawnRotation;
	if (!World || !ComputeProjectileSpawnTransform(SpawnLocation, SpawnRotation))
	{
		UE_LOG(LogProjectWHGAS, Warning, TEXT("SpawnFannedProjectiles: aborted (World=%d, ComputeProjectileSpawnTransform failed)"), World != nullptr);
		return;
	}

	int32 NumProjectiles = 1;
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		// 공용 수(스킬2 장판과 같이 씀) + 투사체 전용 추가 수
		NumProjectiles = FMath::Max(1, FMath::RoundToInt(ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetProjectileCountAttribute())
			+ ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetProjectileBonusCountAttribute())));
	}

	UE_LOG(LogProjectWHGAS, Log, TEXT("SpawnFannedProjectiles: NumProjectiles=%d (Class=%s)"), NumProjectiles, *GetNameSafe(ProjectileClassToSpawn.Get()));

	const float AngleStep = (NumProjectiles > 1) ? ProjectileFanSpreadDegrees / (NumProjectiles - 1) : 0.f;
	const float StartYaw = SpawnRotation.Yaw - ProjectileFanSpreadDegrees / 2.f;

	// Fan-spread siblings all spawn at the same SpawnLocation (only their Yaw differs), so without
	// this they'd physically block each other at spawn (Projectile-vs-Projectile collision) and
	// stop dead before ever moving apart, even though OnHit already ignores the gameplay reaction.
	TArray<AWHProjectile*> SpawnedThisVolley;

	for (int32 i = 0; i < NumProjectiles; ++i)
	{
		FRotator ThisRotation = SpawnRotation;
		ThisRotation.Yaw = (NumProjectiles > 1) ? (StartYaw + AngleStep * i) : SpawnRotation.Yaw;

		// 지연 스폰: BeginPlay(발사 소리) 전에 둘째 발부터 소리를 끈다
		AWHProjectile* Projectile = World->SpawnActorDeferred<AWHProjectile>(ProjectileClassToSpawn,
			FTransform(ThisRotation, SpawnLocation), Character, Character, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Projectile)
		{
			Projectile->SetLaunchSoundMuted(i > 0);
			Projectile->FinishSpawning(FTransform(ThisRotation, SpawnLocation));
		}

		if (Projectile)
		{
			UE_LOG(LogProjectWHGAS, Log, TEXT("SpawnFannedProjectiles: [%d] spawned %s at %s (Yaw=%.1f)"),
				i, *Projectile->GetName(), *SpawnLocation.ToString(), ThisRotation.Yaw);
			Projectile->SetDamageEffectClass(DamageEffectClass);
			Projectile->SetStaggerEffectClass(StaggerEffectClass);
			Projectile->SetSourceAbilityTags(InSourceAbilityTags);

			for (AWHProjectile* Sibling : SpawnedThisVolley)
			{
				if (Sibling->GetCollisionComponent())
				{
					Sibling->GetCollisionComponent()->IgnoreActorWhenMoving(Projectile, true);
				}
				if (Projectile->GetCollisionComponent())
				{
					Projectile->GetCollisionComponent()->IgnoreActorWhenMoving(Sibling, true);
				}
			}
			SpawnedThisVolley.Add(Projectile);
		}
		else
		{
			UE_LOG(LogProjectWHGAS, Warning, TEXT("SpawnFannedProjectiles: [%d] SpawnActor FAILED (class=%s, loc=%s)"),
				i, *GetNameSafe(ProjectileClassToSpawn.Get()), *SpawnLocation.ToString());
		}
	}
}

void UWHGameplayAbility::ApplyCooldown(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo) const
{
	// 쿨타임 없음 상태: 쿨타임을 아예 걸지 않는다. 태그가 본인 클라에도 복제되므로 예측 쪽도 똑같이 건너뛴다
	// (걸고 나서 서버가 지우면 클라의 예측 쿨타임이 맞춰질 서버 효과가 없어 영영 안 풀린다)
	const UAbilitySystemComponent* OwnerASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	const FGameplayTag NoCooldownTag = FGameplayTag::RequestGameplayTag(TEXT("State.Buff.NoCooldown"), false);
	if (OwnerASC && NoCooldownTag.IsValid() && OwnerASC->HasMatchingGameplayTag(NoCooldownTag))
	{
		return;
	}

	UGameplayEffect* CooldownGE = GetCooldownGameplayEffect();
	if (!CooldownGE || BaseCooldownSeconds <= 0.f)
	{
		UE_LOG(LogProjectWHGAS, Log, TEXT("ApplyCooldown [%s]: no scaled cooldown (CooldownGE=%s, BaseCooldownSeconds=%.2f) -> Super::ApplyCooldown"),
			*GetNameSafe(this), *GetNameSafe(CooldownGE), BaseCooldownSeconds);
		Super::ApplyCooldown(Handle, ActorInfo, ActivationInfo);
		return;
	}

	FGameplayEffectSpecHandle SpecHandle = MakeOutgoingGameplayEffectSpec(
		Handle, ActorInfo, ActivationInfo, CooldownGE->GetClass(), GetAbilityLevel(Handle, ActorInfo));
	if (!SpecHandle.IsValid())
	{
		UE_LOG(LogProjectWHGAS, Warning, TEXT("ApplyCooldown [%s]: MakeOutgoingGameplayEffectSpec FAILED for %s"),
			*GetNameSafe(this), *GetNameSafe(CooldownGE));
		return;
	}

	float ReductionPercent = 0.f;
	if (UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr)
	{
		ReductionPercent = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetSkillCooldownReductionPercentAttribute());
	}

	const float FinalDuration = BaseCooldownSeconds * (1.f - ReductionPercent);
	SpecHandle.Data->SetDuration(FinalDuration, true);

	UE_LOG(LogProjectWHGAS, Log, TEXT("ApplyCooldown [%s]: BaseCooldownSeconds=%.2f ReductionPercent=%.2f -> FinalDuration=%.2f (GE=%s)"),
		*GetNameSafe(this), BaseCooldownSeconds, ReductionPercent, FinalDuration, *GetNameSafe(CooldownGE));

	ApplyGameplayEffectSpecToOwner(Handle, ActorInfo, ActivationInfo, SpecHandle);
}

void UWHGameplayAbility::OnMontageCompleted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UWHGameplayAbility::OnMontageInterrupted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}
