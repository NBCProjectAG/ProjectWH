#include "WHCosmicBeam.h"
#include "WHCosmicCollapse.h"
#include "WHCosmicStatics.h"
#include "AbilitySystemGlobals.h"
#include "Components/SphereComponent.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "WH/Combat/WHCombatStatics.h"

AWHCosmicBeam::AWHCosmicBeam()
{
	// 끝점(벽에서 끊김)이 시전자 회전을 따라가야 해서 레이저가 나가는 동안만 클라이언트에서 돈다
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	CollisionComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ProjectileMovementComponent->InitialSpeed = 0.0f;
	ProjectileMovementComponent->MaxSpeed = 0.0f;
	ProjectileMovementComponent->bAutoActivate = false;
	VFXComponent->bAutoActivate = false;
	InitialLifeSpan = 0.0f;
}

void AWHCosmicBeam::BeginPlay()
{
	Super::BeginPlay();

	// 각 머신이 스스로 시전자에 붙고 같은 시간표로 돈다 (Instigator는 스폰과 함께 복제된다)
	if (AActor* Caster = GetInstigator())
	{
		AttachToActor(Caster, FAttachmentTransformRules::KeepWorldTransform);
	}
	SetLifeSpan(ChargeSeconds + BeamSeconds + 1.0f);

	if (GetNetMode() != NM_DedicatedServer && ChargeVFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAttached(ChargeVFX, RootComponent, NAME_None, FVector::ZeroVector, FRotator::ZeroRotator,
			FVector(ChargeVFXScale), EAttachLocation::KeepRelativeOffset, true, ENCPoolMethod::None);
	}

	FTimerHandle StartTimerHandle;
	GetWorldTimerManager().SetTimer(StartTimerHandle, this, &AWHCosmicBeam::StartBeam, FMath::Max(ChargeSeconds, KINDA_SMALL_NUMBER), false);
}

FVector AWHCosmicBeam::GetBeamEnd() const
{
	const FVector Start = GetActorLocation();
	const FVector End = Start + GetActorForwardVector() * BeamLength;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(WHCosmicBeam), false, this);
	Params.AddIgnoredActor(GetInstigator());
	FHitResult Hit;
	return GetWorld()->LineTraceSingleByObjectType(Hit, Start, End, FCollisionObjectQueryParams(ECC_WorldStatic), Params) ? Hit.ImpactPoint : End;
}

void AWHCosmicBeam::StartBeam()
{
	if (GetNetMode() != NM_DedicatedServer)
	{
		VFXComponent->SetVariableVec3(BeamEndParameter, GetBeamEnd());
		VFXComponent->Activate(true);
		SetActorTickEnabled(true);
		FWHCombatStatics::PlayCameraShake(this, FireShakeLevel, GetActorLocation());
	}

	FTimerHandle EndTimerHandle;
	GetWorldTimerManager().SetTimer(EndTimerHandle, this, &AWHCosmicBeam::EndBeam, BeamSeconds, false);

	if (HasAuthority())
	{
		TickBeamDamage();
		GetWorldTimerManager().SetTimer(DamageTimerHandle, this, &AWHCosmicBeam::TickBeamDamage, TickInterval, true);
	}
}

void AWHCosmicBeam::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	VFXComponent->SetVariableVec3(BeamEndParameter, GetBeamEnd());
}

void AWHCosmicBeam::TickBeamDamage()
{
	const FVector Start = GetActorLocation();
	const FVector End = GetBeamEnd();

	FCollisionQueryParams Params(SCENE_QUERY_STAT(WHCosmicBeamHit), false, this);
	TArray<FHitResult> Hits;
	GetWorld()->SweepMultiByObjectType(Hits, Start, End, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(BeamRadius), Params);

	TSet<AActor*> HitThisTick;
	for (const FHitResult& Hit : Hits)
	{
		AActor* Actor = Hit.GetActor();
		if (!FWHCosmicStatics::IsEnemy(GetInstigator(), Actor) || HitThisTick.Contains(Actor))
		{
			continue;
		}
		HitThisTick.Add(Actor);
		HitActors.Add(Actor);

		FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this,
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor), DamageEffectClass, SourceAbilityTags, DamageId);
		FWHCosmicStatics::AddMass(GetInstigator(), Actor, MassPerTick, CollapseClass, DamageEffectClass, SourceAbilityTags, false);
	}

	if (HitThisTick.Num() > 0)
	{
		// 맞는 동안 틱마다: 끝점 ImpactVFX + ImpactShakeLevel 흔들림
		FHitResult EndHit;
		EndHit.Location = EndHit.ImpactPoint = End;
		EndHit.Normal = EndHit.ImpactNormal = FVector::UpVector;
		Multicast_OnImpact(EndHit);
	}
}

void AWHCosmicBeam::EndBeam()
{
	GetWorldTimerManager().ClearTimer(DamageTimerHandle);
	SetActorTickEnabled(false);
	VFXComponent->Deactivate();

	if (!HasAuthority() || EndCollapseMinMass <= 0)
	{
		return;
	}

	// 레이저에 맞은 적 중 별가루가 충분한 적이 한꺼번에 붕괴
	for (const TWeakObjectPtr<AActor>& Weak : HitActors)
	{
		AActor* Actor = Weak.Get();
		if (FWHCosmicStatics::IsEnemy(GetInstigator(), Actor) && FWHCosmicStatics::GetMass(Actor) >= EndCollapseMinMass)
		{
			FWHCosmicStatics::ForceCollapse(GetInstigator(), Actor, CollapseClass, DamageEffectClass, SourceAbilityTags);
		}
	}
}
