#include "WHCosmicProjectile.h"
#include "WHCosmicCollapse.h"
#include "WHCosmicSatellite.h"
#include "WHCosmicSettings.h"
#include "WHCosmicStatics.h"
#include "AbilitySystemGlobals.h"
#include "Components/SphereComponent.h"
#include "EngineUtils.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/Combat/WHCombatSettings.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Combat/WHLockOnComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "Components/AudioComponent.h"
#include "Net/UnrealNetwork.h"

AWHCosmicProjectile::AWHCosmicProjectile()
{
}

void AWHCosmicProjectile::BeginPlay()
{
	Super::BeginPlay();

	// 충돌 설정은 모든 머신에서: 클라이언트가 그리는 탄도 몬스터에 막히지 않아야 한다
	if (CollisionComponent)
	{
		if (bPierceEnemies)
		{
			// 벽·바닥(WorldStatic)에만 부딪히고, 적 판정은 PierceRadius 범위 검사로 따로 한다
			CollisionComponent->SetCollisionResponseToAllChannels(ECR_Ignore);
			CollisionComponent->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		}
		else if (bDragEnemies)
		{
			CollisionComponent->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		}
	}

	if (!HasAuthority())
	{
		// 서버가 정한 비행 시간은 스폰과 함께 이미 와 있다
		if (bLobToTarget)
		{
			PlayLobSound();
		}
		return;
	}

	// 크기 단계를 쓰면 관통 판정 폭 = 보이는 반지름, 폭발 단계는 강화만큼 올린다
	if (bPierceEnemies && GetSizeDiameter() > 0.0f)
	{
		PierceRadius = GetSizeDiameter() * 0.5f;
	}
	if (ExplosionLevel > 0)
	{
		ExplosionLevel = FMath::Max(1, ExplosionLevel + AppliedModifier.ExplosionLevelDelta);
	}
	// 갈라지는 횟수: 부모가 정해 준 게 없으면(맨 처음 탄) BP 값 + 강화
	if (RemainingSplits < 0)
	{
		RemainingSplits = SplitCount > 0 ? FMath::Max(0, SplitGenerations + AppliedModifier.SplitGenerationsDelta) : 0;
	}

	if (bLobToTarget)
	{
		LaunchLob();
		PlayLobSound();
	}

	// The spawning ability sets the damage GE/source tags right after SpawnActor (i.e. after this
	// BeginPlay), and the satellite copies them — so wait a tick before spawning it.
	if (SatelliteClass)
	{
		GetWorldTimerManager().SetTimerForNextTick(this, &AWHCosmicProjectile::SpawnSatellite);
	}

	if (bDragEnemies && CollisionComponent)
	{
		CollisionComponent->SetGenerateOverlapEvents(true);
		CollisionComponent->OnComponentBeginOverlap.AddDynamic(this, &AWHCosmicProjectile::OnDragOverlap);
		GetWorldTimerManager().SetTimer(DragTimerHandle, this, &AWHCosmicProjectile::TickDrag, GetDefault<UWHCosmicSettings>()->PullTickSeconds, true);
	}

	// 첫 판정은 다음 틱부터: 스폰한 어빌리티가 피해 GE·소스 태그를 SpawnActor 직후(이 BeginPlay 뒤)에 넣는다
	if (bPierceEnemies)
	{
		LastPierceLocation = GetActorLocation();
		GetWorldTimerManager().SetTimer(PierceTimerHandle, this, &AWHCosmicProjectile::TickPierce, GetDefault<UWHCosmicSettings>()->PullTickSeconds, true);
	}

	if (BurstAfterSeconds > 0.0f)
	{
		FTimerHandle BurstTimerHandle;
		GetWorldTimerManager().SetTimer(BurstTimerHandle, this, &AWHCosmicProjectile::Burst, BurstAfterSeconds, false);
	}
}

void AWHCosmicProjectile::Burst()
{
	if (bHasImpacted)
	{
		return;
	}
	// 마지막 구간까지 훑되, 튕기기가 여기서 다시 Burst를 부르지 않도록 TickPierce 전에 막는다
	bHasImpacted = true;
	if (bPierceEnemies)
	{
		TickPierce();
	}

	FHitResult Hit;
	Hit.Location = Hit.ImpactPoint = GetActorLocation();
	Hit.ImpactNormal = Hit.Normal = FVector::UpVector;

	if (CollisionComponent)
	{
		CollisionComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	OnServerImpact(Hit, nullptr);
	Multicast_OnImpact(Hit);
	FinishImpact();
}

void AWHCosmicProjectile::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(AWHCosmicProjectile, LobFlightTime, COND_InitialOnly);
}

void AWHCosmicProjectile::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// BlackHole: wherever it stops (wall or lifespan), everything it dragged collapses there
	if (bDragEnemies && HasAuthority() && (EndPlayReason == EEndPlayReason::Destroyed))
	{
		FWHCosmicStatics::SpawnCollapse(GetInstigator(), GetActorLocation(), nullptr, CollapseClass, DamageEffectClass, SourceAbilityTags);
	}
	Super::EndPlay(EndPlayReason);
}

void AWHCosmicProjectile::OnServerHitTarget(AActor* Target, const FHitResult& Hit)
{
	FWHCosmicStatics::AddMass(GetInstigator(), Target, MassPerHit, CollapseClass, DamageEffectClass, SourceAbilityTags, bCanTriggerCollapse);

	if (SplashMassRadius > 0.0f)
	{
		TArray<AActor*> Splashed;
		FWHCosmicStatics::GatherEnemiesInRadius(GetInstigator(), GetWorld(), Hit.ImpactPoint, SplashMassRadius, Splashed);
		for (AActor* Actor : Splashed)
		{
			if (Actor != Target)
			{
				FWHCosmicStatics::AddMass(GetInstigator(), Actor, SplashMass, CollapseClass, DamageEffectClass, SourceAbilityTags, bCanTriggerCollapse);
			}
		}
	}
}

float AWHCosmicProjectile::GetImpactRadius() const
{
	return ExplosionLevel > 0 ? GetDefault<UWHCombatSettings>()->GetExplosionRadius(ExplosionLevel) : ImpactRadius;
}

void AWHCosmicProjectile::OnServerImpact(const FHitResult& Hit, AActor* DirectTarget)
{
	if (bCollapseAtImpact)
	{
		FWHCosmicStatics::SpawnCollapse(GetInstigator(), Hit.ImpactPoint, nullptr, CollapseClass, DamageEffectClass, SourceAbilityTags);
	}

	if (RemainingSplits > 0 && SplitCount > 0 && SplitProjectileClass)
	{
		SpawnSplitProjectiles(Hit.ImpactPoint + Hit.ImpactNormal * 80.0f, DirectTarget);
	}

	// 적이든 바닥이든 터진 자리 반경 안의 적 전부 (직접 맞은 적은 이미 맞았으니 뺀다)
	const float Radius = GetImpactRadius();
	if (Radius <= 0.0f)
	{
		return;
	}

	TArray<AActor*> Nearby;
	FWHCosmicStatics::GatherEnemiesInRadius(GetInstigator(), GetWorld(), Hit.ImpactPoint, Radius, Nearby);
	for (AActor* Actor : Nearby)
	{
		if (Actor == DirectTarget)
		{
			continue;
		}
		FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this,
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor), DamageEffectClass, SourceAbilityTags, DamageId);
		FWHCosmicStatics::AddMass(GetInstigator(), Actor, MassPerHit, CollapseClass, DamageEffectClass, SourceAbilityTags, bCanTriggerCollapse);
	}
}

void AWHCosmicProjectile::SpawnSatellite()
{
	AActor* Caster = GetInstigator();
	if (!Caster)
	{
		return;
	}

	int32 Existing = 0;
	for (TActorIterator<AWHCosmicSatellite> It(GetWorld()); It; ++It)
	{
		if (It->GetInstigator() == Caster && !It->IsSeeking())
		{
			++Existing;
		}
	}
	if (Existing >= MaxSatellites)
	{
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = Caster;
	SpawnParams.Instigator = GetInstigator();
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.bDeferConstruction = true;

	if (AWHCosmicSatellite* Satellite = GetWorld()->SpawnActor<AWHCosmicSatellite>(SatelliteClass, Caster->GetActorTransform(), SpawnParams))
	{
		Satellite->Init(Existing * 360.0f / FMath::Max(1, MaxSatellites), MassPerHit, CollapseClass, DamageEffectClass, SourceAbilityTags);
		Satellite->FinishSpawning(Caster->GetActorTransform());
	}
}

void AWHCosmicProjectile::OnDragOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	HitPassingEnemy(OtherActor);
}

bool AWHCosmicProjectile::HitPassingEnemy(AActor* Enemy)
{
	if (!FWHCosmicStatics::IsEnemy(GetInstigator(), Enemy) || DraggedActors.Contains(Enemy))
	{
		return false;
	}

	DraggedActors.Add(Enemy);
	FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this,
		UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Enemy), DamageEffectClass, SourceAbilityTags, DamageId);
	FWHCosmicStatics::AddMass(GetInstigator(), Enemy, MassPerHit, CollapseClass, DamageEffectClass, SourceAbilityTags, bCanTriggerCollapse);
	return true;
}

void AWHCosmicProjectile::TickPierce()
{
	// 직전 판정 자리부터 지금 자리까지 통째로 훑는다 (프레임이 끊겨 한 번에 멀리 가도 사이의 적을 놓치지 않게)
	const FVector Current = GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WHCosmicPierce), false, this);
	TArray<FHitResult> Hits;
	GetWorld()->SweepMultiByObjectType(Hits, LastPierceLocation, Current, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(PierceRadius), Params);
	LastPierceLocation = Current;

	for (const FHitResult& Hit : Hits)
	{
		if (HitPassingEnemy(Hit.GetActor()) && BounceCount > 0)
		{
			// 튕기는 탄은 한 번에 한 적만: 맞힌 적에서 다음 적으로 꺾고 이번 판정은 끝낸다
			Bounce(Hit.GetActor());
			return;
		}
	}
}

void AWHCosmicProjectile::Bounce(AActor* HitEnemy)
{
	if (bHasImpacted)
	{
		return;
	}

	Multicast_BounceHit(HitEnemy->GetActorLocation());

	// 다음 적: 방금 맞은 적에서 가장 가까운, 아직 안 맞은 적
	AActor* Next = nullptr;
	if (++BouncesDone <= BounceCount)
	{
		TArray<AActor*> Nearby;
		FWHCosmicStatics::GatherEnemiesInRadius(GetInstigator(), GetWorld(), HitEnemy->GetActorLocation(), BounceSeekRadius, Nearby);
		float BestDistanceSq = TNumericLimits<float>::Max();
		for (AActor* Candidate : Nearby)
		{
			const float DistanceSq = FVector::DistSquared(Candidate->GetActorLocation(), HitEnemy->GetActorLocation());
			if (!DraggedActors.Contains(Candidate) && DistanceSq < BestDistanceSq)
			{
				BestDistanceSq = DistanceSq;
				Next = Candidate;
			}
		}
	}

	if (Next)
	{
		const float Speed = FMath::Max(ProjectileMovementComponent->Velocity.Size(), ProjectileMovementComponent->InitialSpeed);
		ProjectileMovementComponent->Velocity = (Next->GetActorLocation() - GetActorLocation()).GetSafeNormal() * Speed;
		ProjectileMovementComponent->bIsHomingProjectile = true;
		ProjectileMovementComponent->HomingTargetComponent = Next->GetRootComponent();
		ProjectileMovementComponent->HomingAccelerationMagnitude = BounceHomingAcceleration;
		return;
	}

	if (bCollapseLastBounce)
	{
		FWHCosmicStatics::ForceCollapse(GetInstigator(), HitEnemy, CollapseClass, DamageEffectClass, SourceAbilityTags);
	}
	Burst();
}

void AWHCosmicProjectile::Multicast_BounceHit_Implementation(FVector Location)
{
	// 튕길 때 맞은 자리 연출 (탄은 계속 날아가므로 Multicast_OnImpact를 쓰지 않는다)
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (ImpactVFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ImpactVFX, Location, GetActorRotation(), FVector(ImpactVFXScale));
	}
	FWHCombatStatics::PlayCameraShake(this, ImpactShakeLevel, Location);
}

void AWHCosmicProjectile::LaunchLob()
{
	const AWHCharacter* Caster = Cast<AWHCharacter>(GetInstigator());
	const AActor* LockTarget = Caster && Caster->GetLockOnComponent() ? Caster->GetLockOnComponent()->GetLockTarget() : nullptr;
	const FVector Start = GetActorLocation();
	FVector Target = LockTarget ? UWHLockOnComponent::GetTargetPoint(LockTarget) : Start + GetActorForwardVector().GetSafeNormal2D() * LobDistance;

	if (!LockTarget)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WHCosmicLob), false, GetInstigator());
		FHitResult Ground;
		if (GetWorld()->LineTraceSingleByObjectType(Ground, Target + FVector(0.f, 0.f, 300.f), Target - FVector(0.f, 0.f, 2000.f),
			FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			Target = Ground.ImpactPoint;
		}
	}

	FVector Velocity;
	const float GravityZ = GetWorld()->GetGravityZ() * ProjectileMovementComponent->ProjectileGravityScale;
	if (UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, Velocity, Start, Target, GravityZ, LobArc))
	{
		ProjectileMovementComponent->MaxSpeed = 0.0f;
		ProjectileMovementComponent->Velocity = Velocity;
		SetActorRotation(Velocity.Rotation());

		// 포물선은 수평 속도가 일정하다. 탄은 중심이 닿기 전에 반지름만큼 먼저 닿는다
		const float HorizontalSpeed = Velocity.Size2D();
		LobFlightTime = HorizontalSpeed > KINDA_SMALL_NUMBER ? FVector::Dist2D(Start, Target) / HorizontalSpeed : 0.0f;
		const float LandingFallSpeed = FMath::Abs(Velocity.Z + GravityZ * LobFlightTime);
		if (CollisionComponent && LandingFallSpeed > KINDA_SMALL_NUMBER)
		{
			LobFlightTime = FMath::Max(0.0f, LobFlightTime - CollisionComponent->GetScaledSphereRadius() / LandingFallSpeed);
		}
	}
}

void AWHCosmicProjectile::PlayLobSound()
{
	if (!LobSound || bLaunchSoundMuted || LobFlightTime <= 0.0f || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	// 재생 속도 = 소리 길이 / 비행 시간 → 다 재생되는 순간이 바닥에 닿는 순간
	const float Pitch = FMath::Clamp(LobSound->GetDuration() / LobFlightTime, LobSoundMinPitch, LobSoundMaxPitch);
	LobAudioComponent = UGameplayStatics::SpawnSoundAttached(LobSound, RootComponent, NAME_None, FVector::ZeroVector,
		EAttachLocation::KeepRelativeOffset, true, 1.0f, Pitch, 0.0f, LobSoundAttenuation);
}

void AWHCosmicProjectile::OnImpactCosmetic(const FHitResult& HitResult)
{
	Super::OnImpactCosmetic(HitResult);

	if (LobAudioComponent)
	{
		LobAudioComponent->FadeOut(LobSoundStopFadeSeconds, 0.0f);
		LobAudioComponent = nullptr;
	}
}

void AWHCosmicProjectile::SpawnSplitProjectiles(const FVector& Origin, const AActor* Exclude)
{
	TArray<AActor*> Nearby;
	FWHCosmicStatics::GatherEnemiesInRadius(GetInstigator(), GetWorld(), Origin, SplitSeekRadius, Nearby);
	Nearby.Remove(const_cast<AActor*>(Exclude));
	Nearby.Sort([&Origin](const AActor& A, const AActor& B)
	{
		return FVector::DistSquared(A.GetActorLocation(), Origin) < FVector::DistSquared(B.GetActorLocation(), Origin);
	});

	// 같은 자리에서 나오므로 서로 부딪혀 멈추지 않게 한다 (SpawnFannedProjectiles와 같은 이유)
	TArray<AWHCosmicProjectile*> Spawned;
	for (int32 i = 0; i < SplitCount; ++i)
	{
		// 가까운 적부터 하나씩, 적이 모자라면 고르게 퍼지며 살짝 아래로
		AActor* Target = Nearby.IsValidIndex(i) ? Nearby[i] : nullptr;
		const float Yaw = 360.0f * i / SplitCount;
		const FVector Direction = Target ? (Target->GetActorLocation() - Origin).GetSafeNormal() : FRotator(-15.0f, Yaw, 0.0f).Vector();

		// 튀어 오르기가 있으면 먼저 분수처럼 위로 (적을 향한 쪽으로 기울여서)
		const bool bRise = SplitRiseSeconds > 0.0f;
		const float RiseYaw = Target ? Direction.Rotation().Yaw : Yaw;
		const FVector LaunchDirection = bRise ? FRotator(SplitRisePitch, RiseYaw, 0.0f).Vector() : Direction;
		const FTransform SpawnTransform(LaunchDirection.Rotation(), Origin);

		if (AWHCosmicProjectile* Split = GetWorld()->SpawnActorDeferred<AWHCosmicProjectile>(SplitProjectileClass, SpawnTransform,
			GetOwner(), GetInstigator(), ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Split->SetDamageEffectClass(DamageEffectClass);
			Split->SetSourceAbilityTags(SourceAbilityTags);
			Split->SetLaunchSoundMuted(true);	// 시전이 아니라 터진 자리에서 갈라져 나온 것

			// 남은 갈라지기를 물려준다: 한 번 더 갈라질 수 있으면 같은 방식으로 SubSplitCount개씩
			Split->RemainingSplits = RemainingSplits - 1;
			if (Split->RemainingSplits > 0)
			{
				Split->SplitProjectileClass = SplitProjectileClass;
				Split->SplitCount = SubSplitCount;
				Split->SubSplitCount = SubSplitCount;
				Split->SplitSeekRadius = SplitSeekRadius;
				Split->SplitRiseSeconds = SplitRiseSeconds;
				Split->SplitRiseSpeed = SplitRiseSpeed;
				Split->SplitRisePitch = SplitRisePitch;
			}

			for (AWHCosmicProjectile* Other : Spawned)
			{
				Split->GetCollisionComponent()->IgnoreActorWhenMoving(Other, true);
				Other->GetCollisionComponent()->IgnoreActorWhenMoving(Split, true);
			}
			Split->FinishSpawning(SpawnTransform);
			Spawned.Add(Split);

			if (bRise)
			{
				UProjectileMovementComponent* Movement = Split->GetProjectileMovement();
				Movement->Velocity = LaunchDirection * SplitRiseSpeed;
				Movement->ProjectileGravityScale = 1.0f;
				FTimerHandle SeekTimerHandle;
				Split->GetWorldTimerManager().SetTimer(SeekTimerHandle,
					FTimerDelegate::CreateUObject(Split, &AWHCosmicProjectile::StartSeek, TWeakObjectPtr<AActor>(Target), Direction), SplitRiseSeconds, false);
			}
		}
	}
}

void AWHCosmicProjectile::StartSeek(TWeakObjectPtr<AActor> Target, FVector FallbackDirection)
{
	AActor* SeekTarget = Target.Get();
	const FVector Direction = SeekTarget ? (SeekTarget->GetActorLocation() - GetActorLocation()).GetSafeNormal() : FallbackDirection;
	ProjectileMovementComponent->ProjectileGravityScale = 0.0f;
	ProjectileMovementComponent->Velocity = Direction * ProjectileMovementComponent->InitialSpeed;
	if (SeekTarget)
	{
		ProjectileMovementComponent->bIsHomingProjectile = true;
		ProjectileMovementComponent->HomingTargetComponent = SeekTarget->GetRootComponent();
		ProjectileMovementComponent->HomingAccelerationMagnitude = BounceHomingAcceleration;
	}
}

void AWHCosmicProjectile::TickDrag()
{
	for (const TWeakObjectPtr<AActor>& Dragged : DraggedActors)
	{
		if (AActor* Actor = Dragged.Get())
		{
			FWHCosmicStatics::PullToward(Actor, GetActorLocation(), DragSpeed, GetDefault<UWHCosmicSettings>()->PullTickSeconds);
		}
	}
}
