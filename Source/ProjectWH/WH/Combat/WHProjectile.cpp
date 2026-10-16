#include "WHProjectile.h"
#include "Components/SphereComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Core/WHPlayerState.h"
#include "WHCombatStatics.h"
#include "WHPersistentField.h"
#include "EngineUtils.h"

AWHProjectile::AWHProjectile()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	// Sphere collision setup
	CollisionComponent = CreateDefaultSubobject<USphereComponent>(TEXT("SphereComp"));
	CollisionComponent->InitSphereRadius(15.0f);
	CollisionComponent->SetCollisionProfileName(TEXT("Projectile"));
	CollisionComponent->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	CollisionComponent->SetCollisionResponseToAllChannels(ECR_Ignore);
	CollisionComponent->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	CollisionComponent->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	CollisionComponent->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	CollisionComponent->OnComponentHit.AddDynamic(this, &AWHProjectile::OnHit);
	RootComponent = CollisionComponent;

	// Projectile Movement setup (straight magic trajectory)
	ProjectileMovementComponent = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovementComp"));
	ProjectileMovementComponent->UpdatedComponent = CollisionComponent;
	ProjectileMovementComponent->InitialSpeed = 2500.0f;
	ProjectileMovementComponent->MaxSpeed = 2500.0f;
	ProjectileMovementComponent->bRotationFollowsVelocity = true;
	ProjectileMovementComponent->bShouldBounce = false;
	ProjectileMovementComponent->ProjectileGravityScale = 0.0f;

	// No Niagara System assigned here — each subclass BP picks its own asset in Class Defaults.
	// Auto-activates so simply assigning an asset is enough to see it play, no code needed per-BP.
	VFXComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("VFXComponent"));
	VFXComponent->SetupAttachment(RootComponent);
	VFXComponent->bAutoActivate = true;

	InitialLifeSpan = 5.0f;
}

bool AWHProjectile::IsFriendlyTarget(const AActor* TargetActor) const
{
	if (!TargetActor || !GetInstigator())
	{
		return false;
	}

	const AWHCharacter* InstigatorChar = Cast<AWHCharacter>(GetInstigator());
	const AWHCharacter* TargetChar = Cast<AWHCharacter>(TargetActor);

	if (InstigatorChar && TargetChar)
	{
		const FGameplayTag InstigatorTeam = InstigatorChar->GetTeamTag();
		const FGameplayTag TargetTeam = TargetChar->GetTeamTag();

		// If both have valid team tags and they match, treat as friendly (e.g. Team.Player == Team.Player)
		if (InstigatorTeam.IsValid() && TargetTeam.IsValid() && InstigatorTeam.MatchesTagExact(TargetTeam))
		{
			return true;
		}
	}

	return false;
}

void AWHProjectile::BeginPlay()
{
	Super::BeginPlay();

	// Ignore instigator collision so projectile doesn't collide with caster immediately upon spawn
	if (CollisionComponent && GetInstigator())
	{
		CollisionComponent->IgnoreActorWhenMoving(GetInstigator(), true);
	}

	// In co-op, ignore movement collision with allied characters of the same team
	if (CollisionComponent && GetInstigator())
	{
		for (TActorIterator<AWHCharacter> It(GetWorld()); It; ++It)
		{
			if (AWHCharacter* OtherChar = *It)
			{
				if (IsFriendlyTarget(OtherChar))
				{
					CollisionComponent->IgnoreActorWhenMoving(OtherChar, true);
				}
			}
		}
	}
}

void AWHProjectile::OnHit(
	UPrimitiveComponent* HitComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	FVector NormalImpulse,
	const FHitResult& Hit)
{
	// Ignore self or instigator
	if (!OtherActor || OtherActor == this || OtherActor == GetInstigator())
	{
		return;
	}

	// Ignore other projectiles (e.g. a fan-spread volley spawns several at the same point, which
	// would otherwise register an immediate mutual hit and destroy each other before ever moving)
	if (OtherActor->IsA<AWHProjectile>())
	{
		return;
	}

	// Friendly fire filter: Ignore hits between allies with matching team tag
	if (IsFriendlyTarget(OtherActor))
	{
		return;
	}

	// Server handles gameplay consequences (damage, parry)
	if (HasAuthority())
	{
		if (bHasImpacted)
		{
			return;
		}
		bHasImpacted = true;

		AActor* DirectTarget = nullptr;
		if (UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(OtherActor))
		{
			// Invulnerable targets (e.g. mid-dodge) take no damage and cannot be parry-countered
			if (FWHCombatStatics::IsInvulnerable(TargetASC))
			{
				if (CollisionComponent)
				{
					CollisionComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				}
				OnServerImpact(Hit, nullptr);
				Multicast_OnImpact(Hit);
				Destroy();
				return;
			}

			// Check for Parry Counter window on target (GDD: both melee and ranged attacks can trigger parry)
			const FGameplayTag CheckTag = FWHCombatStatics::ResolveTag(ParryTelegraphTag, TEXT("State.Monster.Telegraph.Parryable"));

			FGameplayEffectSpecHandle StaggerSpec;
			if (StaggerEffectClass && CheckTag.IsValid() && TargetASC->HasMatchingGameplayTag(CheckTag))
			{
				StaggerSpec = TargetASC->MakeOutgoingSpec(StaggerEffectClass, 1.0f, TargetASC->MakeEffectContext());
			}
			if (FWHCombatStatics::TryApplyParryStagger(TargetASC, CheckTag, StaggerSpec, OtherActor))
			{
				if (AWHPlayerState* WHPS = GetInstigator() ? GetInstigator()->GetPlayerState<AWHPlayerState>() : nullptr)
				{
					WHPS->AddStat(EWHStatType::ParriesSucceeded);
				}
			}

			// Persistent-tree skills (e.g. Skill2) deliver damage via a spawned AoE field instead of
			// hitting this one target directly — the field handles its own repeated damage ticks.
			if (FieldClassToSpawnOnImpact)
			{
				SpawnPersistentField(Hit);
			}
			else if (DamageEffectClass)
			{
				if (!FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this, TargetASC, DamageEffectClass, SourceAbilityTags))
				{
					UE_LOG(LogTemp, Warning, TEXT("[AWHProjectile] Damage skipped: Instigator ASC is null for %s!"), *GetNameSafe(GetInstigator()));
				}
			}

			OnServerHitTarget(OtherActor, Hit);
			DirectTarget = OtherActor;
		}

		// Disable collision immediately to prevent duplicate hits during teardown
		if (CollisionComponent)
		{
			CollisionComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}

		OnServerImpact(Hit, DirectTarget);

		// Broadcast impact VFX/SFX to all clients
		Multicast_OnImpact(Hit);

		Destroy();
	}
}

void AWHProjectile::SpawnPersistentField(const FHitResult& Hit)
{
	UWorld* World = GetWorld();
	if (!World || !FieldClassToSpawnOnImpact)
	{
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = GetOwner();
	SpawnParams.Instigator = GetInstigator();
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	if (AWHPersistentField* Field = World->SpawnActor<AWHPersistentField>(FieldClassToSpawnOnImpact, Hit.ImpactPoint, FRotator::ZeroRotator, SpawnParams))
	{
		Field->SetDamageEffectClass(DamageEffectClass);
		Field->SetSourceAbilityTags(SourceAbilityTags);
	}
}

void AWHProjectile::Multicast_OnImpact_Implementation(const FHitResult& HitResult)
{
	// Dedicated server is headless, only clients and listen host execute cosmetic events
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (ImpactVFX)
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ImpactVFX, HitResult.ImpactPoint, GetActorRotation(), FVector(ImpactVFXScale));
		}
		FWHCombatStatics::PlayCameraShake(this, ImpactShakeLevel, HitResult.ImpactPoint);
		OnProjectileImpact(HitResult);
	}
}
