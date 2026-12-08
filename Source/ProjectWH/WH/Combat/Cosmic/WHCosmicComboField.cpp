#include "WHCosmicComboField.h"
#include "WHCosmicCollapse.h"
#include "WHCosmicSettings.h"
#include "WHCosmicStatics.h"
#include "AbilitySystemGlobals.h"
#include "AIController.h"
#include "Components/SphereComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "WH/Combat/WHCombatStatics.h"

void AWHCosmicComboField::BeginPlay()
{
	// 대기 VFX가 켜지기 전에 방향을 잡는다. 장판이 시전자 발밑이면 시전자가 보는 방향
	if (bFaceWindupVFXFromInstigator && WindupVFXComponent)
	{
		if (const APawn* Caster = GetInstigator())
		{
			const FVector ToField = (GetActorLocation() - Caster->GetActorLocation()).GetSafeNormal2D();
			const float Yaw = ToField.IsNearlyZero() ? Caster->GetActorRotation().Yaw : ToField.Rotation().Yaw;
			WindupVFXComponent->SetWorldRotation(FRotator(0.0f, Yaw, 0.0f));
		}
	}

	Super::BeginPlay();

	if (GetNetMode() != NM_DedicatedServer && (TickVFX || TickSound || TickShakeLevel > 0))
	{
		// 서버 피해 틱과 같은 일정: 대기가 있으면 대기 끝에 첫 틱, 없으면 TickInterval 뒤
		GetWorldTimerManager().SetTimer(TickVFXTimerHandle, this, &AWHCosmicComboField::PlayTickVFX, TickInterval, true,
			ActivationDelay > 0.0f ? ActivationDelay : TickInterval);
	}

	if (HasAuthority() && PullSpeed > 0.0f)
	{
		GetWorldTimerManager().SetTimer(PullTimerHandle, this, &AWHCosmicComboField::TickPull, GetDefault<UWHCosmicSettings>()->PullTickSeconds, true);
	}

	if (HasAuthority() && bContainEnemies)
	{
		// 장판이 켜지는 순간(대기 끝)부터 가둔다
		const float ContainTick = GetDefault<UWHCosmicSettings>()->PullTickSeconds;
		GetWorldTimerManager().SetTimer(ContainTimerHandle, this, &AWHCosmicComboField::TickContain, ContainTick, true,
			ActivationDelay > 0.0f ? ActivationDelay : ContainTick);
	}
}

void AWHCosmicComboField::TickContain()
{
	const FVector Center = GetActorLocation();
	const float Radius = GetFieldRadius();

	TArray<AActor*> Nearby;
	FWHCosmicStatics::GatherEnemiesInRadius(GetInstigator(), GetWorld(), Center, Radius * 2.0f, Nearby);

	if (!bContainStarted)
	{
		bContainStarted = true;
		for (AActor* Actor : Nearby)
		{
			if (FVector::Dist2D(Actor->GetActorLocation(), Center) <= Radius)
			{
				ContainedActors.Add(Actor);
				if (bStunContained)
				{
					// 가두기는 장판이 켜질 때 시작하므로 남은 시간 = FieldDuration
					FWHCombatStatics::ApplyStagger(GetInstigator(), UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor), FieldDuration, StaggerImpulseLevel);
					RootInPlace(Cast<ACharacter>(Actor));
				}
			}
		}
	}

	for (AActor* Actor : Nearby)
	{
		if (!FWHCosmicStatics::CanBePulled(Actor))
		{
			continue;
		}

		// 몸 둘레까지 벽 안쪽(갇힌 적) / 바깥쪽(나머지)에 있게 되돌린다
		FVector FromCenter = Actor->GetActorLocation() - Center;
		FromCenter.Z = 0.0f;
		const float Distance = FromCenter.Size();
		const float BodyRadius = Actor->GetSimpleCollisionRadius() + ContainWallPadding;
		const bool bContained = ContainedActors.Contains(Actor);
		const float Limit = bContained ? Radius - BodyRadius : Radius + BodyRadius;
		if (bContained ? Distance <= Limit : Distance >= Limit)
		{
			continue;
		}

		// 쓸어 옮기면 벽에 몰린 적끼리 막혀 못 돌아온다 → 바로 옮기고 겹침은 이동 컴포넌트가 풀게 둔다.
		// 한 번에 다 옮기면 툭 튀므로 ContainPushSpeed로 나눠 민다
		const FVector Dir = Distance > KINDA_SMALL_NUMBER ? FromCenter / Distance : FVector::ForwardVector;
		const float Needed = FMath::Max(Limit, 0.0f) - Distance;
		const float MaxStep = ContainPushSpeed * GetWorldTimerManager().GetTimerRate(ContainTimerHandle);
		Actor->AddActorWorldOffset(Dir * FMath::Clamp(Needed, -MaxStep, MaxStep), false);
	}
}

void AWHCosmicComboField::OnCollapseInside(const AActor* CollapseInstigator, const FVector& Location, AActor* CollapsedTarget)
{
	if (!HasAuthority() || CollapseSpreadMass <= 0 || !bContainStarted || bFieldEnded || CollapseInstigator != GetInstigator()
		|| FVector::Dist2D(Location, GetActorLocation()) > GetFieldRadius())
	{
		return;
	}

	// 반경으로 다시 모으면 벽 바깥에 붙은 적도 몸 둘레가 걸려 들어온다 → 갇힌 적에게만.
	// 퍼진 별가루로 새 붕괴가 생기면 이 함수가 다시 불리므로 복사본을 돈다
	const TArray<TWeakObjectPtr<AActor>> Prisoners = ContainedActors.Array();
	for (const TWeakObjectPtr<AActor>& Prisoner : Prisoners)
	{
		if (AActor* Actor = Prisoner.Get(); Actor && Actor != CollapsedTarget && FWHCosmicStatics::IsEnemy(GetInstigator(), Actor))
		{
			FWHCosmicStatics::AddMass(GetInstigator(), Actor, CollapseSpreadMass, CollapseClass, DamageEffectClass, SourceAbilityTags);
		}
	}
}

void AWHCosmicComboField::RootInPlace(ACharacter* Character)
{
	UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Movement || !FWHCosmicStatics::CanBePulled(Character))
	{
		return;
	}

	// AI 이동을 멈추고 이동 모드를 꺼 둔다 (MOVE_None → 풀 때 MOVE_Walking)
	if (AAIController* AI = Cast<AAIController>(Character->GetController()))
	{
		AI->StopMovement();
	}
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
}

float AWHCosmicComboField::GetFieldRadius() const
{
	return CollisionComponent->GetScaledSphereRadius();
}

void AWHCosmicComboField::PlayTickVFX()
{
	FWHCombatStatics::PlayCameraShake(this, TickShakeLevel, GetActorLocation());
	if (TickSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, TickSound, GetActorLocation(), 1.f, 1.f, 0.f, TickSoundAttenuation);
	}
	if (!TickVFX)
	{
		return;
	}

	if (TickVFXRingCount <= 0)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, TickVFX, GetActorLocation(), FRotator::ZeroRotator, FVector(TickVFXScale));
		return;
	}

	// 테두리를 따라 고르게, 틱마다 반 칸씩 돌려 같은 자리에만 솟지 않게
	const float Radius = GetFieldRadius() * TickVFXRingRadiusScale;
	const float Step = 360.0f / TickVFXRingCount;
	const float Offset = FMath::FRand() * Step;
	for (int32 i = 0; i < TickVFXRingCount; ++i)
	{
		const float Yaw = Offset + Step * i;
		const FVector Location = GetActorLocation() + FRotator(0.0f, Yaw, 0.0f).Vector() * Radius;
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, TickVFX, Location, FRotator(0.0f, Yaw, 0.0f), FVector(TickVFXScale));
	}
}

void AWHCosmicComboField::OnServerTickTarget(AActor* Target)
{
	FWHCosmicStatics::AddMass(GetInstigator(), Target, MassPerTick, CollapseClass, DamageEffectClass, SourceAbilityTags, false);

	if (StaggerSeconds > 0.0f)
	{
		FWHCombatStatics::ApplyStagger(GetInstigator(), UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target), StaggerSeconds, StaggerImpulseLevel);
	}

	ACharacter* Character = Cast<ACharacter>(Target);
	UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Movement || !FWHCosmicStatics::CanBePulled(Target))
	{
		return;
	}

	// 처음 닿은 적만 묶는다 (AI 이동을 멈추고 이동 모드를 꺼 둔다)
	bool bAlreadyRooted = false;
	RootedActors.Add(Target, &bAlreadyRooted);
	if (RootSeconds > 0.0f && !bAlreadyRooted)
	{
		RootInPlace(Character);

		// 장판이 먼저 사라져도 풀리도록 적 쪽에 묶어 둔다
		FTimerHandle UnrootTimerHandle;
		GetWorldTimerManager().SetTimer(UnrootTimerHandle, FTimerDelegate::CreateWeakLambda(Character, [Movement]()
		{
			if (IsValid(Movement) && Movement->MovementMode == MOVE_None)
			{
				Movement->SetMovementMode(MOVE_Walking);
			}
		}), RootSeconds, false);
	}
}

void AWHCosmicComboField::TickPull()
{
	TArray<AActor*> Nearby;
	FWHCosmicStatics::GatherEnemiesInRadius(GetInstigator(), GetWorld(), GetActorLocation(), GetFieldRadius(), Nearby);
	for (AActor* Actor : Nearby)
	{
		FWHCosmicStatics::PullToward(Actor, GetActorLocation(), PullSpeed, GetDefault<UWHCosmicSettings>()->PullTickSeconds);
	}
}

void AWHCosmicComboField::OnFieldEnded()
{
	GetWorldTimerManager().ClearTimer(PullTimerHandle);
	GetWorldTimerManager().ClearTimer(TickVFXTimerHandle);
	GetWorldTimerManager().ClearTimer(ContainTimerHandle);
	bFieldEnded = true;

	if (HasAuthority() && bStunContained)
	{
		for (const TWeakObjectPtr<AActor>& Prisoner : ContainedActors)
		{
			const ACharacter* Character = Cast<ACharacter>(Prisoner.Get());
			UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
			if (Movement && Movement->MovementMode == MOVE_None)
			{
				Movement->SetMovementMode(MOVE_Walking);
			}
		}
	}

	if (GetNetMode() != NM_DedicatedServer)
	{
		if (EndVFX)
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, EndVFX, GetActorLocation() + EndVFXOffset, FRotator::ZeroRotator, FVector(EndVFXScale));
		}
		FWHCombatStatics::PlayCameraShake(this, EndShakeLevel, GetActorLocation());
	}

	if (!HasAuthority() || EndCollapseMinMass <= 0)
	{
		return;
	}

	TArray<AActor*> Nearby;
	FWHCosmicStatics::GatherEnemiesInRadius(GetInstigator(), GetWorld(), GetActorLocation(), GetFieldRadius(), Nearby);
	for (AActor* Actor : Nearby)
	{
		if (FWHCosmicStatics::GetMass(Actor) >= EndCollapseMinMass)
		{
			FWHCosmicStatics::ForceCollapse(GetInstigator(), Actor, CollapseClass, DamageEffectClass, SourceAbilityTags);
		}
	}
}
