#include "WHCosmicSatellite.h"
#include "WHCosmicStatics.h"
#include "AbilitySystemGlobals.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Net/UnrealNetwork.h"
#include "WH/Combat/WHCombatStatics.h"

AWHCosmicSatellite::AWHCosmicSatellite()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	VFXComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("VFXComponent"));
	VFXComponent->SetupAttachment(RootComponent);
	VFXComponent->bAutoActivate = true;
}

void AWHCosmicSatellite::Init(float InPhaseDegrees, int32 InMassPerHit, TSubclassOf<AWHCosmicCollapse> InCollapseClass,
	TSubclassOf<UGameplayEffect> InDamageEffectClass, const FGameplayTagContainer& InSourceAbilityTags)
{
	PhaseDegrees = InPhaseDegrees;
	MassPerHit = InMassPerHit;
	CollapseClass = InCollapseClass;
	DamageEffectClass = InDamageEffectClass;
	SourceAbilityTags = InSourceAbilityTags;
}

void AWHCosmicSatellite::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AWHCosmicSatellite, PhaseDegrees, COND_InitialOnly);
}

void AWHCosmicSatellite::BeginPlay()
{
	Super::BeginPlay();
	SetLifeSpan(Lifetime);
}

void AWHCosmicSatellite::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;

	if (SeekTarget)
	{
		if (!IsValid(SeekTarget))
		{
			if (HasAuthority())
			{
				Destroy();
			}
			return;
		}

		const FVector ToTarget = SeekTarget->GetActorLocation() - GetActorLocation();
		const float Step = SeekSpeed * DeltaSeconds;
		if (ToTarget.Size() > Step)
		{
			SetActorLocation(GetActorLocation() + ToTarget.GetSafeNormal() * Step);
			return;
		}

		if (HasAuthority())
		{
			FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this,
				UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(SeekTarget), DamageEffectClass, SourceAbilityTags, DamageId);
			FWHCosmicStatics::AddMass(GetInstigator(), SeekTarget, MassPerHit, CollapseClass, DamageEffectClass, SourceAbilityTags);
			Multicast_Impact(SeekTarget->GetActorLocation());
			Destroy();
		}
		return;
	}

	const AActor* Caster = GetInstigator();
	if (!Caster)
	{
		if (HasAuthority())
		{
			Destroy();
		}
		return;
	}

	const float Angle = FMath::DegreesToRadians(PhaseDegrees + Age * OrbitSpeed);
	SetActorLocation(Caster->GetActorLocation() + FVector(FMath::Cos(Angle) * OrbitRadius, FMath::Sin(Angle) * OrbitRadius, OrbitHeight));

	if (HasAuthority())
	{
		TArray<AActor*> Nearby;
		FWHCosmicStatics::GatherEnemiesInRadius(GetInstigator(), GetWorld(), GetActorLocation(), SeekRadius, Nearby);
		AActor* Closest = nullptr;
		float ClosestDistSq = TNumericLimits<float>::Max();
		for (AActor* Actor : Nearby)
		{
			const float DistSq = FVector::DistSquared(Actor->GetActorLocation(), GetActorLocation());
			if (DistSq < ClosestDistSq)
			{
				ClosestDistSq = DistSq;
				Closest = Actor;
			}
		}
		if (Closest)
		{
			Multicast_Seek(Closest);
		}
	}
}

void AWHCosmicSatellite::Multicast_Seek_Implementation(AActor* Target)
{
	SeekTarget = Target;
	// Even if the target dies on the way, finish quickly instead of orbiting nothing
	SetLifeSpan(SeekTimeout);
}

void AWHCosmicSatellite::Multicast_Impact_Implementation(FVector Location)
{
	if (GetNetMode() != NM_DedicatedServer && ImpactVFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ImpactVFX, Location, FRotator::ZeroRotator, FVector(ImpactVFXScale));
	}
}
