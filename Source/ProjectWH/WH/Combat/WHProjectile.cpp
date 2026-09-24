#include "WHProjectile.h"
#include "Components/SphereComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"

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

	InitialLifeSpan = 5.0f;
}

void AWHProjectile::BeginPlay()
{
	Super::BeginPlay();

	// Ignore instigator collision so projectile doesn't collide with caster immediately upon spawn
	if (CollisionComponent && GetInstigator())
	{
		CollisionComponent->IgnoreActorWhenMoving(GetInstigator(), true);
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

	// Server handles gameplay consequences (damage, parry)
	if (HasAuthority())
	{
		if (UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(OtherActor))
		{
			// Check for Parry Counter window on target (GDD: both melee and ranged attacks can trigger parry)
			const FGameplayTag CheckTag = ParryTelegraphTag.IsValid()
				? ParryTelegraphTag
				: FGameplayTag::RequestGameplayTag(TEXT("State.Monster.Telegraph.Parryable"), false);

			if (CheckTag.IsValid() && TargetASC->HasMatchingGameplayTag(CheckTag))
			{
				UE_LOG(LogTemp, Log, TEXT("[AWHProjectile] >>> RANGED PARRY COUNTER TRIGGERED on %s! <<<"), *OtherActor->GetName());

				if (StaggerEffectClass)
				{
					FGameplayEffectSpecHandle StaggerSpec = TargetASC->MakeOutgoingSpec(StaggerEffectClass, 1.0f, TargetASC->MakeEffectContext());
					if (StaggerSpec.IsValid())
					{
						TargetASC->ApplyGameplayEffectSpecToSelf(*StaggerSpec.Data.Get());
					}
				}
			}

			// Apply magic projectile damage
			if (DamageEffectClass)
			{
				UAbilitySystemComponent* SourceASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetInstigator());
				if (!SourceASC)
				{
					SourceASC = TargetASC;
				}

				FGameplayEffectContextHandle ContextHandle = SourceASC->MakeEffectContext();
				ContextHandle.AddInstigator(GetInstigator(), this);
				FGameplayEffectSpecHandle DamageSpec = SourceASC->MakeOutgoingSpec(DamageEffectClass, 1.0f, ContextHandle);
				if (DamageSpec.IsValid())
				{
					const FGameplayTag MagicDamageTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Damage.Magic"), false);
					if (MagicDamageTag.IsValid())
					{
						DamageSpec.Data->AddDynamicAssetTag(MagicDamageTag);
					}
					TargetASC->ApplyGameplayEffectSpecToSelf(*DamageSpec.Data.Get());
				}
			}
		}

		OnProjectileImpact(Hit);
		Destroy();
	}
}
