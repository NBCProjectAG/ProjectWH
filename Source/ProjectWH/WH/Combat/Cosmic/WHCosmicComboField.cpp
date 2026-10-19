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

	if (GetNetMode() != NM_DedicatedServer && (TickVFX || TickShakeLevel > 0))
	{
		// 서버 피해 틱과 같은 일정: 대기가 있으면 대기 끝에 첫 틱, 없으면 TickInterval 뒤
		GetWorldTimerManager().SetTimer(TickVFXTimerHandle, this, &AWHCosmicComboField::PlayTickVFX, TickInterval, true,
			ActivationDelay > 0.0f ? ActivationDelay : TickInterval);
	}

	if (HasAuthority() && PullSpeed > 0.0f)
	{
		GetWorldTimerManager().SetTimer(PullTimerHandle, this, &AWHCosmicComboField::TickPull, GetDefault<UWHCosmicSettings>()->PullTickSeconds, true);
	}
}

float AWHCosmicComboField::GetFieldRadius() const
{
	return CollisionComponent->GetScaledSphereRadius();
}

void AWHCosmicComboField::PlayTickVFX()
{
	FWHCombatStatics::PlayCameraShake(this, TickShakeLevel, GetActorLocation());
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
		if (AAIController* AI = Cast<AAIController>(Character->GetController()))
		{
			AI->StopMovement();
		}
		Movement->StopMovementImmediately();
		Movement->DisableMovement();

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

	if (GetNetMode() != NM_DedicatedServer)
	{
		if (EndVFX)
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, EndVFX, GetActorLocation(), FRotator::ZeroRotator, FVector(EndVFXScale));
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
