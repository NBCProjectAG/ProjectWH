#include "WHCosmicPulsarBolt.h"
#include "WHCosmicStatics.h"
#include "AbilitySystemGlobals.h"
#include "Components/SphereComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "WH/Combat/WHCombatStatics.h"

AWHCosmicPulsarBolt::AWHCosmicPulsarBolt()
{
	ProjectileMovementComponent->InitialSpeed = 0.0f;
	ProjectileMovementComponent->MaxSpeed = 0.0f;
	ProjectileMovementComponent->bAutoActivate = false;
	CollisionComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AWHCosmicPulsarBolt::BeginPlay()
{
	Super::BeginPlay();
	SetLifeSpan(FirstShotDelay + NumShots * ShotInterval + VFXLingerSeconds);

	if (HasAuthority())
	{
		// First shot a tick later: the damage GE/source tags are set right after SpawnActor
		GetWorldTimerManager().SetTimer(ShotTimerHandle, this, &AWHCosmicPulsarBolt::FireShot, ShotInterval, true, FirstShotDelay);
	}
}

void AWHCosmicPulsarBolt::FireShot()
{
	const FVector Start = GetActorLocation();
	const FVector Direction = GetActorForwardVector();

	FCollisionQueryParams Params(SCENE_QUERY_STAT(PulsarBeam), false, GetInstigator());
	Params.AddIgnoredActor(this);

	float Length = BeamRange;
	FHitResult WallHit;
	if (GetWorld()->LineTraceSingleByObjectType(WallHit, Start, Start + Direction * BeamRange, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		Length = WallHit.Distance;
	}

	TArray<FHitResult> Hits;
	GetWorld()->SweepMultiByObjectType(Hits, Start, Start + Direction * Length, FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(BeamRadius), Params);

	TSet<AActor*> HitThisShot;
	for (const FHitResult& Hit : Hits)
	{
		AActor* Actor = Hit.GetActor();
		if (!FWHCosmicStatics::IsEnemy(GetInstigator(), Actor) || HitThisShot.Contains(Actor))
		{
			continue;
		}
		HitThisShot.Add(Actor);

		FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this,
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor), DamageEffectClass, SourceAbilityTags, DamageId);
		FWHCosmicStatics::AddMass(GetInstigator(), Actor, MassPerHit, CollapseClass, DamageEffectClass, SourceAbilityTags);
	}

	Multicast_ShowBeam(Start, Direction.Rotation(), Length);

	if (++ShotsFired >= NumShots)
	{
		GetWorldTimerManager().ClearTimer(ShotTimerHandle);
	}
}

void AWHCosmicPulsarBolt::Multicast_ShowBeam_Implementation(FVector Start, FRotator Direction, float Length)
{
	if (GetNetMode() == NM_DedicatedServer || !BeamVFX)
	{
		return;
	}

	// Spawned inactive so the length is in place before the first frame
	if (UNiagaraComponent* Beam = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, BeamVFX, Start, Direction, FVector(1.0f, BeamVFXWidthScale, BeamVFXWidthScale), true, false))
	{
		Beam->SetVariableFloat(BeamLengthParameter, Length);
		Beam->Activate();
	}
}
