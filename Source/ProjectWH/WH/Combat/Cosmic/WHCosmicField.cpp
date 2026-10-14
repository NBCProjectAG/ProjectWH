#include "WHCosmicField.h"
#include "WHCosmicCollapse.h"
#include "WHCosmicSettings.h"
#include "WHCosmicStatics.h"
#include "AbilitySystemGlobals.h"
#include "Components/SphereComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "WH/Combat/WHCombatStatics.h"

AWHCosmicField::AWHCosmicField()
{
	CoreVFXComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("CoreVFXComponent"));
	CoreVFXComponent->SetupAttachment(RootComponent);
	CoreVFXComponent->bAutoActivate = true;

	StarCircleVFXComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("StarCircleVFXComponent"));
	StarCircleVFXComponent->SetupAttachment(RootComponent);
	StarCircleVFXComponent->bAutoActivate = false;

	// Only the falling stars tick, and only while there are some
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
}

void AWHCosmicField::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority() && PullSpeed > 0.0f)
	{
		GetWorldTimerManager().SetTimer(PullTimerHandle, this, &AWHCosmicField::TickPull, GetDefault<UWHCosmicSettings>()->PullTickSeconds, true, FMath::Max(ActivationDelay, GetDefault<UWHCosmicSettings>()->PullTickSeconds));
	}

	if (GetNetMode() != NM_DedicatedServer)
	{
		StarCircleVFXComponent->SetRelativeLocation(FVector(0.0f, 0.0f, StarSpawnHeight));
		StarCircleVFXComponent->Activate(true);
	}

	if (StarVFX && StarsPerSecond > 0.0f)
	{
		// Stars spawned right before the field ends still need to land: stay around for one more fall.
		// Also on the server, whose destroy replicates and would cut the clients' stars short.
		SetLifeSpan(GetLifeSpan() + StarSpawnHeight / FMath::Max(StarMaxSpeed, 1.0f));

		if (GetNetMode() != NM_DedicatedServer)
		{
			GetWorldTimerManager().SetTimer(StarSpawnTimerHandle, this, &AWHCosmicField::SpawnStar, 1.0f / StarsPerSecond, true, ActivationDelay);
		}
	}
}

void AWHCosmicField::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (const FFallingStar& Star : FallingStars)
	{
		if (Star.VFX.IsValid())
		{
			Star.VFX->Deactivate();
		}
	}
	FallingStars.Reset();
	Super::EndPlay(EndPlayReason);
}

void AWHCosmicField::SpawnStar()
{
	const FVector2D Offset = FMath::RandPointInCircle(StarSpawnRadius);
	FFallingStar Star;
	Star.Location = GetActorLocation() + FVector(Offset.X, Offset.Y, StarSpawnHeight);
	Star.VFX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, StarVFX, Star.Location);
	if (Star.VFX.IsValid())
	{
		FallingStars.Add(Star);
		SetActorTickEnabled(true);
	}
}

void AWHCosmicField::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	for (int32 i = FallingStars.Num() - 1; i >= 0; --i)
	{
		if (!MoveStar(FallingStars[i], DeltaSeconds))
		{
			FallingStars.RemoveAtSwap(i);
		}
	}
	if (FallingStars.IsEmpty())
	{
		SetActorTickEnabled(false);
	}
}

bool AWHCosmicField::MoveStar(FFallingStar& Star, float DeltaSeconds)
{
	UNiagaraComponent* VFX = Star.VFX.Get();
	if (!VFX)
	{
		return false;
	}

	Star.Speed = FMath::Min(Star.Speed + StarGravity * DeltaSeconds, StarMaxSpeed);
	const FVector Next = Star.Location - FVector(0.0f, 0.0f, Star.Speed * DeltaSeconds);

	// Everything solid: the ground and enemies' capsules. Overlap-only volumes (this and other fields) and the
	// caster's party are passed through.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(CosmicFieldStar), false, this);
	if (GetInstigator())
	{
		Params.AddIgnoredActor(GetInstigator());
	}
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_Pawn);

	TArray<FHitResult> Hits;
	GetWorld()->LineTraceMultiByObjectType(Hits, Star.Location, Next, Objects, Params);
	for (const FHitResult& Hit : Hits)
	{
		const UPrimitiveComponent* HitComponent = Hit.GetComponent();
		if (!HitComponent || HitComponent->GetCollisionResponseToChannel(ECC_WorldDynamic) != ECR_Block || IsFriendlyTarget(Hit.GetActor()))
		{
			continue;
		}

		VFX->SetWorldLocation(Hit.ImpactPoint);
		VFX->Deactivate();
		if (StarHitVFX)
		{
			if (UNiagaraComponent* HitVFX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, StarHitVFX, Hit.ImpactPoint, Hit.ImpactNormal.Rotation()))
			{
				FTimerHandle Handle;
				GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(HitVFX, [HitVFX]() { HitVFX->Deactivate(); }), FMath::Max(StarHitVFXDuration, KINDA_SMALL_NUMBER), false);
			}
		}
		return false;
	}

	Star.Location = Next;
	VFX->SetWorldLocation(Next);

	// Nothing below (off the map): drop it once it is well past where the ground should have been
	if (Next.Z < GetActorLocation().Z - StarSpawnHeight)
	{
		VFX->Deactivate();
		return false;
	}
	return true;
}

void AWHCosmicField::OnServerTickTarget(AActor* Target)
{
	FWHCosmicStatics::AddMass(GetInstigator(), Target, MassPerTick, CollapseClass, DamageEffectClass, SourceAbilityTags, bCanTriggerCollapse);
}

void AWHCosmicField::TickPull()
{
	TArray<AActor*> Inside;
	FWHCosmicStatics::GatherEnemiesInRadius(GetInstigator(), GetWorld(), GetActorLocation(), CollisionComponent->GetScaledSphereRadius(), Inside);
	for (AActor* Actor : Inside)
	{
		FWHCosmicStatics::PullToward(Actor, GetActorLocation(), PullSpeed, GetDefault<UWHCosmicSettings>()->PullTickSeconds);
	}
}

void AWHCosmicField::OnFieldEnded()
{
	GetWorldTimerManager().ClearTimer(PullTimerHandle);
	GetWorldTimerManager().ClearTimer(StarSpawnTimerHandle);
	CoreVFXComponent->Deactivate();
	StarCircleVFXComponent->DeactivateImmediate();  // its particle lives for the whole field, so no natural fade

	if (!bBurstOnEnd)
	{
		return;
	}

	if (GetNetMode() != NM_DedicatedServer && BurstVFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, BurstVFX, GetActorLocation());
	}

	if (!HasAuthority())
	{
		return;
	}

	TArray<AActor*> Inside;
	FWHCosmicStatics::GatherEnemiesInRadius(GetInstigator(), GetWorld(), GetActorLocation(), BurstRadius, Inside);
	for (AActor* Actor : Inside)
	{
		FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this,
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor), DamageEffectClass, SourceAbilityTags);
		if (bCanTriggerCollapse && FWHCosmicStatics::GetMass(Actor) >= BurstCollapseMinMass)
		{
			FWHCosmicStatics::ForceCollapse(GetInstigator(), Actor, CollapseClass, DamageEffectClass, SourceAbilityTags);
		}
	}
}
