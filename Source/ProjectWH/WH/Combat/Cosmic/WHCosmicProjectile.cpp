#include "WHCosmicProjectile.h"
#include "WHCosmicCollapse.h"
#include "WHCosmicSatellite.h"
#include "WHCosmicSettings.h"
#include "WHCosmicStatics.h"
#include "AbilitySystemGlobals.h"
#include "Components/SphereComponent.h"
#include "EngineUtils.h"
#include "WH/Combat/WHCombatStatics.h"

AWHCosmicProjectile::AWHCosmicProjectile()
{
}

void AWHCosmicProjectile::BeginPlay()
{
	Super::BeginPlay();

	if (!HasAuthority())
	{
		return;
	}

	// The spawning ability sets the damage GE/source tags right after SpawnActor (i.e. after this
	// BeginPlay), and the satellite copies them — so wait a tick before spawning it.
	if (SatelliteClass)
	{
		GetWorldTimerManager().SetTimerForNextTick(this, &AWHCosmicProjectile::SpawnSatellite);
	}

	if (bDragEnemies && CollisionComponent)
	{
		CollisionComponent->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		CollisionComponent->SetGenerateOverlapEvents(true);
		CollisionComponent->OnComponentBeginOverlap.AddDynamic(this, &AWHCosmicProjectile::OnDragOverlap);
		GetWorldTimerManager().SetTimer(DragTimerHandle, this, &AWHCosmicProjectile::TickDrag, GetDefault<UWHCosmicSettings>()->PullTickSeconds, true);
	}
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

void AWHCosmicProjectile::OnServerImpact(const FHitResult& Hit, AActor* DirectTarget)
{
	// 적이든 바닥이든 터진 자리 반경 안의 적 전부 (직접 맞은 적은 이미 맞았으니 뺀다)
	if (ImpactRadius <= 0.0f)
	{
		return;
	}

	TArray<AActor*> Nearby;
	FWHCosmicStatics::GatherEnemiesInRadius(GetInstigator(), GetWorld(), Hit.ImpactPoint, ImpactRadius, Nearby);
	for (AActor* Actor : Nearby)
	{
		if (Actor == DirectTarget)
		{
			continue;
		}
		FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this,
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor), DamageEffectClass, SourceAbilityTags);
		FWHCosmicStatics::AddMass(GetInstigator(), Actor, MassPerHit, CollapseClass, DamageEffectClass, SourceAbilityTags);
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
	if (!FWHCosmicStatics::IsEnemy(GetInstigator(), OtherActor) || DraggedActors.Contains(OtherActor))
	{
		return;
	}

	DraggedActors.Add(OtherActor);
	FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this,
		UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(OtherActor), DamageEffectClass, SourceAbilityTags);
	FWHCosmicStatics::AddMass(GetInstigator(), OtherActor, MassPerHit, CollapseClass, DamageEffectClass, SourceAbilityTags);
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
