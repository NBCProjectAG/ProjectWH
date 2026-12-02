#include "WHCosmicConstellation.h"
#include "WHCosmicCollapse.h"
#include "WHCosmicStatics.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/SphereComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/Combat/WHLockOnComponent.h"

AWHCosmicConstellation::AWHCosmicConstellation()
{
	CollisionComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ProjectileMovementComponent->InitialSpeed = 0.0f;
	ProjectileMovementComponent->MaxSpeed = 0.0f;
	ProjectileMovementComponent->bAutoActivate = false;
	VFXComponent->bAutoActivate = false;
	InitialLifeSpan = 0.0f;
}

void AWHCosmicConstellation::BeginPlay()
{
	Super::BeginPlay();

	// 끝나면 스스로 없앤다 (CollapseAll). 시간표가 어긋나도 남지 않게 넉넉한 안전 수명
	SetLifeSpan(15.0f);

	// 첫 판정은 다음 틱부터: 스폰한 어빌리티가 피해 GE·소스 태그를 SpawnActor 직후(이 BeginPlay 뒤)에 넣는다
	if (HasAuthority())
	{
		GetWorldTimerManager().SetTimerForNextTick(this, &AWHCosmicConstellation::StartConstellation);
	}
}

bool AWHCosmicConstellation::IsAlive(AActor* Enemy) const
{
	if (!FWHCosmicStatics::IsEnemy(GetInstigator(), Enemy))
	{
		return false;
	}
	const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Enemy);
	return !(TargetDeadTag.IsValid() && ASC && ASC->HasMatchingGameplayTag(TargetDeadTag));
}

FVector AWHCosmicConstellation::GetHeadLocation(const AActor* Enemy)
{
	return Enemy->GetActorLocation() + FVector(0.0f, 0.0f, Enemy->GetSimpleCollisionHalfHeight());
}

void AWHCosmicConstellation::StartConstellation()
{
	StarLocation = GetActorLocation();
	const FVector Direction = GetActorForwardVector().GetSafeNormal2D();

	// 락온 대상이 사거리 안이면 그 대상, 아니면 진행선에서 SeekRadius 안의 적 중 가장 앞에 있는 적
	AActor* First = nullptr;
	const AWHCharacter* Caster = Cast<AWHCharacter>(GetInstigator());
	AActor* LockTarget = Caster && Caster->GetLockOnComponent() ? Caster->GetLockOnComponent()->GetLockTarget() : nullptr;
	if (IsAlive(LockTarget) && FVector::Dist2D(LockTarget->GetActorLocation(), StarLocation) <= Range)
	{
		First = LockTarget;
	}
	else
	{
		TArray<AActor*> Nearby;
		FWHCosmicStatics::GatherEnemiesInRadius(GetInstigator(), GetWorld(), StarLocation, Range + SeekRadius, Nearby);
		float BestAlong = TNumericLimits<float>::Max();
		for (AActor* Candidate : Nearby)
		{
			const FVector ToCandidate = (Candidate->GetActorLocation() - StarLocation) * FVector(1.0f, 1.0f, 0.0f);
			const float Along = FVector::DotProduct(ToCandidate, Direction);
			const float Side = (ToCandidate - Direction * Along).Size();
			if (Along >= 0.0f && Along <= Range && Side <= SeekRadius && Along < BestAlong && IsAlive(Candidate))
			{
				BestAlong = Along;
				First = Candidate;
			}
		}
	}

	if (!First)
	{
		// 사거리 끝(벽이면 벽 앞)까지 날아가 사라진다
		FVector End = StarLocation + GetActorForwardVector() * Range;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WHCosmicConstellation), false, this);
		Params.AddIgnoredActor(GetInstigator());
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByObjectType(Hit, StarLocation, End, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			End = Hit.ImpactPoint;
		}
		FlyTo(End, StrikeLineSeconds, [this]() { Destroy(); });
		return;
	}

	TWeakObjectPtr<AActor> WeakFirst(First);
	FlyTo(GetHeadLocation(First), LinkLineSeconds, [this, WeakFirst]() { ArriveAtEnemy(WeakFirst); });
}

void AWHCosmicConstellation::FlyTo(const FVector& To, float LineSeconds, TFunction<void()> OnArrive)
{
	const float Seconds = FMath::Max(FVector::Dist(StarLocation, To) / TravelSpeed, MinHopSeconds);
	Multicast_Streak(StarLocation, To, Seconds, LineSeconds);
	StarLocation = To;

	FTimerHandle ArriveTimerHandle;
	GetWorldTimerManager().SetTimer(ArriveTimerHandle, FTimerDelegate::CreateWeakLambda(this, MoveTemp(OnArrive)), Seconds, false);
}

void AWHCosmicConstellation::AddLinkMass()
{
	for (const TWeakObjectPtr<AActor>& Weak : LinkedEnemies)
	{
		if (IsAlive(Weak.Get()))
		{
			FWHCosmicStatics::AddMass(GetInstigator(), Weak.Get(), 1, CollapseClass, DamageEffectClass, SourceAbilityTags, false);
		}
	}
}

void AWHCosmicConstellation::ArriveAtEnemy(TWeakObjectPtr<AActor> Enemy)
{
	// 날아오는 동안 죽었어도 자리는 이어진다 (별은 그 자리에 닿음)
	const int32 StarsBefore = LinkedEnemies.Num();
	LinkedEnemies.Add(Enemy);
	if (AActor* Actor = Enemy.Get(); IsAlive(Actor))
	{
		StarLocation = GetHeadLocation(Actor);
		FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this,
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor), DamageEffectClass, SourceAbilityTags, DamageId);
		Multicast_Hits({ FVector_NetQuantize(StarLocation) }, false);

		// 새로 이어진 적은 앞서 이어진 별 몫까지 받는다 → 끝나면 별자리의 적 전원 별가루 = 별 수
		if (StarsBefore > 0)
		{
			FWHCosmicStatics::AddMass(GetInstigator(), Actor, StarsBefore, CollapseClass, DamageEffectClass, SourceAbilityTags, false);
		}
	}
	AddLinkMass();

	// 다음 적: 방금 이어진 자리에서 HopRadius 안의, 아직 안 이어진 가장 가까운 적
	AActor* Next = nullptr;
	if (LinkedEnemies.Num() < StarCount)
	{
		TArray<AActor*> Nearby;
		FWHCosmicStatics::GatherEnemiesInRadius(GetInstigator(), GetWorld(), StarLocation, HopRadius, Nearby);
		float BestDistanceSq = TNumericLimits<float>::Max();
		for (AActor* Candidate : Nearby)
		{
			const float DistanceSq = FVector::DistSquared(Candidate->GetActorLocation(), StarLocation);
			if (DistanceSq < BestDistanceSq && !LinkedEnemies.Contains(Candidate) && IsAlive(Candidate))
			{
				BestDistanceSq = DistanceSq;
				Next = Candidate;
			}
		}
	}

	if (Next)
	{
		TWeakObjectPtr<AActor> WeakNext(Next);
		FlyTo(GetHeadLocation(Next), LinkLineSeconds, [this, WeakNext]() { ArriveAtEnemy(WeakNext); });
		return;
	}
	StartPhantoms();
}

void AWHCosmicConstellation::StartPhantoms()
{
	// 이어진 적들의 가운데·가장 높은 머리·퍼진 반경
	FVector Center = FVector::ZeroVector;
	float TopZ = -TNumericLimits<float>::Max();
	int32 Count = 0;
	for (const TWeakObjectPtr<AActor>& Weak : LinkedEnemies)
	{
		if (const AActor* Actor = Weak.Get())
		{
			Center += Actor->GetActorLocation();
			TopZ = FMath::Max(TopZ, GetHeadLocation(Actor).Z);
			++Count;
		}
	}
	if (Count == 0)
	{
		Center = StarLocation;
		TopZ = StarLocation.Z;
	}
	else
	{
		Center /= Count;
	}

	float Spread = 0.0f;
	for (const TWeakObjectPtr<AActor>& Weak : LinkedEnemies)
	{
		if (const AActor* Actor = Weak.Get())
		{
			Spread = FMath::Max(Spread, FVector::Dist2D(Actor->GetActorLocation(), Center));
		}
	}
	const float Radius = FMath::Max(Spread + PhantomRadiusPadding, PhantomMinRadius);
	const FVector Top(Center.X, Center.Y, TopZ + PhantomHeightAboveHead);

	// 시전자 반대쪽(무리 뒤 하늘) 반원에 고르게. 벽에 막히면 막힌 자리 앞까지
	const FVector Away = GetInstigator() ? (Center - GetInstigator()->GetActorLocation()).GetSafeNormal2D() : GetActorForwardVector().GetSafeNormal2D();
	const float BaseYaw = Away.Rotation().Yaw;
	const int32 PhantomCount = FMath::Max(0, StarCount - LinkedEnemies.Num());
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WHCosmicConstellationPhantom), false, this);
	for (int32 i = 0; i < PhantomCount; ++i)
	{
		const float Yaw = BaseYaw - PhantomArcDegrees * 0.5f + PhantomArcDegrees * (i + 0.5f) / PhantomCount;
		FVector Location = Top + FRotator(0.0f, Yaw, 0.0f).Vector() * Radius;
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByObjectType(Hit, Top, Location, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			Location = Hit.ImpactPoint - (Location - Top).GetSafeNormal() * 50.0f;
		}
		PhantomLocations.Add(Location);
	}

	LinkNextPhantom();
}

void AWHCosmicConstellation::LinkNextPhantom()
{
	if (PhantomsLinked >= PhantomLocations.Num())
	{
		// 별자리 완성: 허공의 별이 없으면 바로 붕괴, 있으면 차례로 내리꽂힌다
		if (PhantomLocations.IsEmpty())
		{
			FTimerHandle CollapseTimerHandle;
			GetWorldTimerManager().SetTimer(CollapseTimerHandle, this, &AWHCosmicConstellation::CollapseAll, FMath::Max(StrikeStartDelay, KINDA_SMALL_NUMBER), false);
			return;
		}
		for (int32 i = 0; i < PhantomLocations.Num(); ++i)
		{
			FTimerHandle StrikeTimerHandle;
			GetWorldTimerManager().SetTimer(StrikeTimerHandle, FTimerDelegate::CreateUObject(this, &AWHCosmicConstellation::StrikeFromPhantom, i),
				FMath::Max(StrikeStartDelay + StrikeInterval * i, KINDA_SMALL_NUMBER), false);
		}
		return;
	}

	const int32 Index = PhantomsLinked;
	FlyTo(PhantomLocations[Index], LinkLineSeconds, [this, Index]()
	{
		// 이 별이 내리꽂힐 때까지 떠 있는다: 남은 허공 자리를 잇는 시간 + 타격 시작 대기 + 자기 차례
		float Remaining = StrikeStartDelay + StrikeInterval * Index;
		for (int32 i = Index + 1; i < PhantomLocations.Num(); ++i)
		{
			Remaining += FMath::Max(FVector::Dist(PhantomLocations[i - 1], PhantomLocations[i]) / TravelSpeed, MinHopSeconds);
		}
		Multicast_Star(PhantomLocations[Index], Remaining, Index);
		AddLinkMass();
		++PhantomsLinked;
		LinkNextPhantom();
	});
}

void AWHCosmicConstellation::StrikeFromPhantom(int32 Index)
{
	for (const TWeakObjectPtr<AActor>& Weak : LinkedEnemies)
	{
		if (AActor* Actor = Weak.Get(); IsAlive(Actor))
		{
			Multicast_Streak(PhantomLocations[Index], GetHeadLocation(Actor), StrikeFallSeconds, StrikeLineSeconds);
		}
	}

	FTimerHandle ApplyTimerHandle;
	GetWorldTimerManager().SetTimer(ApplyTimerHandle, this, &AWHCosmicConstellation::ApplyStrike, StrikeFallSeconds, false);
}

void AWHCosmicConstellation::ApplyStrike()
{
	TArray<FVector_NetQuantize> HitLocations;
	for (const TWeakObjectPtr<AActor>& Weak : LinkedEnemies)
	{
		if (AActor* Actor = Weak.Get(); IsAlive(Actor))
		{
			FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this,
				UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor), DamageEffectClass, SourceAbilityTags, DamageId);
			HitLocations.Add(GetHeadLocation(Actor));
		}
	}
	if (!HitLocations.IsEmpty())
	{
		Multicast_Hits(HitLocations, true);
	}

	if (++StrikesDone >= PhantomLocations.Num())
	{
		FTimerHandle CollapseTimerHandle;
		GetWorldTimerManager().SetTimer(CollapseTimerHandle, this, &AWHCosmicConstellation::CollapseAll, FMath::Max(CollapseDelay, KINDA_SMALL_NUMBER), false);
	}
}

void AWHCosmicConstellation::CollapseAll()
{
	// 앞서 붕괴한 적의 연쇄로 이미 붕괴한 적(별가루가 비었음)은 건너뛴다
	for (const TWeakObjectPtr<AActor>& Weak : LinkedEnemies)
	{
		if (AActor* Actor = Weak.Get(); IsAlive(Actor) && FWHCosmicStatics::GetMass(Actor) > 0)
		{
			FWHCosmicStatics::ForceCollapse(GetInstigator(), Actor, CollapseClass, DamageEffectClass, SourceAbilityTags);
		}
	}
	// 클라이언트의 마지막 연출이 멀티캐스트를 받을 시간을 두고 사라진다
	SetLifeSpan(1.0f);
}

void AWHCosmicConstellation::Multicast_Streak_Implementation(FVector_NetQuantize From, FVector_NetQuantize To, float Seconds, float LineSeconds)
{
	if (GetNetMode() == NM_DedicatedServer || !StreakVFX)
	{
		return;
	}
	if (UNiagaraComponent* Streak = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, StreakVFX, From, FRotator::ZeroRotator,
		FVector(VFXScale), true, false, ENCPoolMethod::None))
	{
		Streak->SetVariableVec3(StreakVelocityParameter, (To - From) / FMath::Max(Seconds, KINDA_SMALL_NUMBER));
		Streak->SetVariableFloat(StreakSecondsParameter, Seconds);
		Streak->SetVariableFloat(LineSecondsParameter, LineSeconds);
		Streak->Activate(true);
	}
}

void AWHCosmicConstellation::Multicast_Star_Implementation(FVector_NetQuantize Location, float Lifetime, int32 PhantomIndex)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (PhantomChimeSound && !PhantomChimeSemitones.IsEmpty())
	{
		const float Semitones = PhantomChimeSemitones[FMath::Clamp(PhantomIndex, 0, PhantomChimeSemitones.Num() - 1)];
		UGameplayStatics::PlaySoundAtLocation(this, PhantomChimeSound, Location, 1.0f, FMath::Pow(2.0f, Semitones / 12.0f), 0.0f, SoundAttenuation);
	}
	if (!StarVFX)
	{
		return;
	}
	if (UNiagaraComponent* Star = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, StarVFX, Location, FRotator::ZeroRotator,
		FVector(VFXScale), true, false, ENCPoolMethod::None))
	{
		Star->SetVariableFloat(StarLifetimeParameter, Lifetime);
		Star->Activate(true);
	}
}

void AWHCosmicConstellation::Multicast_Hits_Implementation(const TArray<FVector_NetQuantize>& Locations, bool bStrike)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	for (const FVector_NetQuantize& Location : Locations)
	{
		if (HitVFX)
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, HitVFX, Location, FRotator::ZeroRotator, FVector(VFXScale));
		}
	}
	if (!Locations.IsEmpty())
	{
		if (bStrike && StrikeSound)
		{
			UGameplayStatics::PlaySoundAtLocation(this, StrikeSound, Locations[0], 1.0f, 1.0f, 0.0f, SoundAttenuation);
		}
		FWHCombatStatics::PlayCameraShake(this, HitShakeLevel, Locations[0]);
	}
}
