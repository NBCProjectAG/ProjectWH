#include "WHCosmicMeteor.h"
#include "Components/SphereComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Combat/WHLockOnComponent.h"

AWHCosmicMeteor::AWHCosmicMeteor()
{
	// 포털에서 기다렸다가 서버가 떨어뜨리고, 그 움직임을 복제한다
	SetReplicateMovement(true);
	ProjectileMovementComponent->InitialSpeed = 0.0f;
	ProjectileMovementComponent->MaxSpeed = 0.0f;
	ProjectileMovementComponent->bRotationFollowsVelocity = false;
	InitialLifeSpan = 6.0f;
}

void AWHCosmicMeteor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHCosmicMeteor, bFalling);
}

void AWHCosmicMeteor::BeginPlay()
{
	if (HasAuthority())
	{
		// 떨어질 곳: 락온 대상 발밑, 아니면 공격 방향 앞 바닥
		const AWHCharacter* Caster = Cast<AWHCharacter>(GetInstigator());
		const AActor* LockTarget = Caster && Caster->GetLockOnComponent() ? Caster->GetLockOnComponent()->GetLockTarget() : nullptr;
		const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
		const FVector Aim = LockTarget ? UWHLockOnComponent::GetTargetPoint(LockTarget) : GetActorLocation() + Forward * TargetDistance;

		FCollisionQueryParams Params(SCENE_QUERY_STAT(WHMeteorGround), false, GetInstigator());
		FHitResult Ground;
		FallTarget = GetWorld()->LineTraceSingleByObjectType(Ground, Aim + FVector(0.f, 0.f, 500.f), Aim - FVector(0.f, 0.f, 2000.f),
			FCollisionObjectQueryParams(ECC_WorldStatic), Params) ? Ground.ImpactPoint : Aim;

		const FVector Portal = FallTarget + FVector(0.f, 0.f, PortalHeight) - Forward * PortalBackOffset;
		SetActorLocationAndRotation(Portal, (FallTarget - Portal).Rotation());
		ProjectileMovementComponent->Velocity = FVector::ZeroVector;
	}

	Super::BeginPlay();

	if (!bFalling)
	{
		VFXComponent->Deactivate();
	}
	if (GetNetMode() != NM_DedicatedServer && PortalVFX)
	{
		// 포털 이펙트는 X축으로 열린다 → 눕힐 땐 X축을 아래로
		const FRotator PortalRotation = bPortalFacesDown ? FRotator(-90.0f, GetActorRotation().Yaw, 0.0f) : GetActorRotation();
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, PortalVFX, GetActorLocation(), PortalRotation, FVector(PortalVFXScale));
	}

	ScheduleFallSound();

	if (HasAuthority())
	{
		FTimerHandle FallTimerHandle;
		GetWorldTimerManager().SetTimer(FallTimerHandle, this, &AWHCosmicMeteor::StartFall, FMath::Max(FallDelay, KINDA_SMALL_NUMBER), false);
	}
}

void AWHCosmicMeteor::ScheduleFallSound()
{
	if (!FallSound || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	// 포털 → 떨어질 곳 (서버가 BeginPlay에서 포털 자리로 옮기고 그쪽을 보게 돌려 둠, 클라는 그 상태로 받는다)
	const float FallDistance = FVector2D(PortalBackOffset, PortalHeight).Size();
	FallSoundLocation = GetActorLocation() + GetActorRotation().Vector() * FallDistance;

	// 충돌 구는 중심이 반지름만큼 남았을 때 땅에 닿는다. 비스듬히 떨어지면 그만큼 더 일찍
	const float SinAngle = FMath::Max(PortalHeight / FMath::Max(FallDistance, 1.0f), 0.1f);
	const float ContactDistance = FMath::Max(0.0f, FallDistance - CollisionComponent->GetScaledSphereRadius() / SinAngle);
	const float Lead = FallDelay + ContactDistance / FallSpeed - FallSoundImpactTime;

	if (Lead > 0.0f)
	{
		GetWorldTimerManager().SetTimer(FallSoundTimerHandle, FTimerDelegate::CreateUObject(this, &AWHCosmicMeteor::PlayFallSound, 0.0f), Lead, false);
	}
	else
	{
		PlayFallSound(-Lead);
	}
}

void AWHCosmicMeteor::PlayFallSound(float StartTime)
{
	UGameplayStatics::PlaySoundAtLocation(this, FallSound, FallSoundLocation, 1.0f, 1.0f, StartTime, FallSoundAttenuation);
}

void AWHCosmicMeteor::StartFall()
{
	ProjectileMovementComponent->MaxSpeed = FallSpeed;
	ProjectileMovementComponent->Velocity = (FallTarget - GetActorLocation()).GetSafeNormal() * FallSpeed;
	bFalling = true;
	OnRep_Falling();
}

void AWHCosmicMeteor::OnRep_Falling()
{
	if (bFalling)
	{
		VFXComponent->Activate(true);
	}
}
