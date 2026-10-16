#include "WHTrapArrowProjectile.h"

#include "WHArrowLauncherTrap.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"

AWHTrapArrowProjectile::AWHTrapArrowProjectile()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicateMovement(true);

	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
	CollisionSphere->InitSphereRadius(12.f);
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	CollisionSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	CollisionSphere->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	CollisionSphere->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	CollisionSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	CollisionSphere->OnComponentHit.AddDynamic(this, &AWHTrapArrowProjectile::HandleHit);
	RootComponent = CollisionSphere;

	ArrowMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ArrowMesh"));
	ArrowMesh->SetupAttachment(RootComponent);
	ArrowMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
	ProjectileMovement->UpdatedComponent = CollisionSphere;
	ProjectileMovement->InitialSpeed = 1800.f;
	ProjectileMovement->MaxSpeed = 1800.f;
	ProjectileMovement->ProjectileGravityScale = 0.f;
	ProjectileMovement->bRotationFollowsVelocity = true;
	ProjectileMovement->bShouldBounce = false;
	InitialLifeSpan = 2.f;
}

void AWHTrapArrowProjectile::Configure(AWHArrowLauncherTrap* InLauncher, float Speed, float Lifetime)
{
	Launcher = InLauncher;
	const float SafeSpeed = FMath::Max(1.f, Speed);
	ProjectileMovement->InitialSpeed = SafeSpeed;
	ProjectileMovement->MaxSpeed = SafeSpeed;
	ProjectileMovement->SetVelocityInLocalSpace(FVector(SafeSpeed, 0.f, 0.f));
	SetLifeSpan(FMath::Max(0.05f, Lifetime));
	if (IsValid(InLauncher))
	{
		CollisionSphere->IgnoreActorWhenMoving(InLauncher, true);
	}
}

void AWHTrapArrowProjectile::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner())
	{
		CollisionSphere->IgnoreActorWhenMoving(GetOwner(), true);
	}
}

void AWHTrapArrowProjectile::HandleHit(UPrimitiveComponent* /*HitComponent*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, FVector /*NormalImpulse*/, const FHitResult& /*Hit*/)
{
	if (!HasAuthority() || !IsValid(OtherActor) || OtherActor == this || OtherActor == Launcher.Get())
	{
		return;
	}
	if (AWHArrowLauncherTrap* Trap = Launcher.Get())
	{
		Trap->HandleProjectileHit(OtherActor);
	}
	Destroy();
}
