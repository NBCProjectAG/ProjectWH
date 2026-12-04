#include "WHCosmicField.h"
#include "WHCosmicCollapse.h"
#include "WHCosmicSettings.h"
#include "WHCosmicStatics.h"
#include "AbilitySystemGlobals.h"
#include "Components/SphereComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/Combat/WHCombatSettings.h"

AWHCosmicField::AWHCosmicField()
{
	CoreVFXComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("CoreVFXComponent"));
	CoreVFXComponent->SetupAttachment(RootComponent);
	CoreVFXComponent->bAutoActivate = true;

	StarCircleVFXComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("StarCircleVFXComponent"));
	StarCircleVFXComponent->SetupAttachment(RootComponent);
	StarCircleVFXComponent->bAutoActivate = false;

	GroundCircleVFXComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("GroundCircleVFXComponent"));
	GroundCircleVFXComponent->SetupAttachment(RootComponent);
	GroundCircleVFXComponent->SetRelativeLocation(FVector(0.0f, 0.0f, 2.0f));  // just above the floor, no z-fighting
	GroundCircleVFXComponent->bAutoActivate = false;

	// Damage comes from the stars, not from standing inside
	bDamageOnTick = false;

	// Only the falling stars tick, and only while there are some
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
}

void AWHCosmicField::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// Arrives with the spawn bunch, before the client's BeginPlay rolls the stars
	DOREPLIFETIME_CONDITION(AWHCosmicField, StarSeed, COND_InitialOnly);
}

void AWHCosmicField::BeginPlay()
{
	if (HasAuthority())
	{
		StarSeed = FMath::Rand();
	}

	Super::BeginPlay();

	if (HasAuthority() && PullSpeed > 0.0f)
	{
		GetWorldTimerManager().SetTimer(PullTimerHandle, this, &AWHCosmicField::TickPull, GetDefault<UWHCosmicSettings>()->PullTickSeconds, true, FMath::Max(ActivationDelay, GetDefault<UWHCosmicSettings>()->PullTickSeconds));
	}

	if (GetNetMode() != NM_DedicatedServer)
	{
		StarCircleVFXComponent->SetRelativeLocation(FVector(0.0f, 0.0f, StarSpawnHeight));
		for (UNiagaraComponent* Circle : { StarCircleVFXComponent.Get(), GroundCircleVFXComponent.Get() })
		{
			if (!CircleSizeParameter.IsNone())
			{
				// Super::BeginPlay already applied FieldScale to the sphere
				Circle->SetVariableFloat(CircleSizeParameter, CollisionComponent->GetUnscaledSphereRadius() * CircleSizePerRadius);
			}
			Circle->Activate(true);
		}
		CircleOpenTime = GetWorld()->GetTimeSeconds();
	}

	if (StarVFX && StarCount > 0)
	{
		// Stars spawned right before the field ends still need to land, and the circles close after that.
		// Also on the server, whose destroy replicates and would cut the clients' stars short.
		SetLifeSpan(GetLifeSpan() + GetStarFallSeconds() + GetCircleCloseSeconds());

		// Same seed on every machine → the server's damaging stars fall where the clients see them
		FRandomStream Stream(StarSeed);
		for (int32 i = 0; i < StarCount; ++i)
		{
			StarSpawnTimes.Add(Stream.FRandRange(0.0f, FieldDuration));
		}
		StarSpawnTimes.Sort();
		StarSpawnTimes[0] = 0.0f;  // the first one drops the moment the circle opens
		const float SpawnRadius = StarSpawnRadius * FieldScale;
		for (int32 i = 0; i < StarCount; ++i)
		{
			const float Angle = Stream.FRandRange(0.0f, UE_TWO_PI);
			const float Distance = SpawnRadius * FMath::Sqrt(Stream.FRand());  // uniform over the disc
			StarSpawnOffsets.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Distance);
		}
		StarSpawnStartTime = GetWorld()->GetTimeSeconds() + ActivationDelay;
		GetWorldTimerManager().SetTimer(StarSpawnTimerHandle, this, &AWHCosmicField::SpawnStar, FMath::Max(ActivationDelay + StarSpawnTimes[0], KINDA_SMALL_NUMBER), false);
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
	// Every star due by now (a slow frame can pass several), then wait for the next one
	const float Elapsed = GetWorld()->GetTimeSeconds() - StarSpawnStartTime;
	while (StarSpawnTimes.IsValidIndex(NextStarIndex) && StarSpawnTimes[NextStarIndex] <= Elapsed + KINDA_SMALL_NUMBER)
	{
		const FVector2D Offset = StarSpawnOffsets[NextStarIndex];
		++NextStarIndex;
		FFallingStar Star;
		Star.Location = GetActorLocation() + FVector(Offset.X, Offset.Y, StarSpawnHeight);
		if (GetNetMode() != NM_DedicatedServer)
		{
			Star.VFX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, StarVFX, Star.Location, FRotator::ZeroRotator, FVector(StarVFXScale));
			if (StarFallSound)
			{
				UGameplayStatics::PlaySoundAtLocation(this, StarFallSound, GetActorLocation() + FVector(Offset.X, Offset.Y, 0.0f), 1.0f,
					FMath::FRandRange(StarFallSoundPitchMin, StarFallSoundPitchMax), 0.0f, StarFallSoundAttenuation);
			}
		}
		if (Star.VFX.IsValid())
		{
			for (const TPair<FName, float>& Param : StarParameterScales)
			{
				const FNiagaraVariable Variable(FNiagaraTypeDefinition::GetFloatDef(), FName(TEXT("User.") + Param.Key.ToString()));
				const TOptional<float> Base = StarVFX->GetExposedParameters().GetParameterOptionalValue<float>(Variable);
				if (Base.IsSet())
				{
					Star.VFX->SetVariableFloat(Param.Key, Base.GetValue() * Param.Value);
				}
			}
		}
		// Kept even without VFX: the server's star still has to land and deal its damage
		FallingStars.Add(Star);
		SetActorTickEnabled(true);
	}

	if (StarSpawnTimes.IsValidIndex(NextStarIndex))
	{
		GetWorldTimerManager().SetTimer(StarSpawnTimerHandle, this, &AWHCosmicField::SpawnStar, FMath::Max(StarSpawnTimes[NextStarIndex] - Elapsed, KINDA_SMALL_NUMBER), false);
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

		// The last star just landed
		if (!StarSpawnTimes.IsValidIndex(NextStarIndex))
		{
			CloseCircles();
		}
	}
}

void AWHCosmicField::CloseCircles()
{
	if (bCirclesClosing)
	{
		return;
	}
	bCirclesClosing = true;

	const float CloseSeconds = GetCircleCloseSeconds();
	if (CloseSeconds <= 0.0f || CircleCloseAgeParameter.IsNone())
	{
		StarCircleVFXComponent->DeactivateImmediate();
		GroundCircleVFXComponent->DeactivateImmediate();
		return;
	}

	// The circle particle was spawned when the circles opened, so its age is the time since then
	const float CloseEndAge = GetWorld()->GetTimeSeconds() - CircleOpenTime + CloseSeconds;
	StarCircleVFXComponent->SetVariableFloat(CircleCloseAgeParameter, CloseEndAge);
	GroundCircleVFXComponent->SetVariableFloat(CircleCloseAgeParameter, CloseEndAge);

	// Their particle lives for the whole field, so switch them off once they are a point again
	GetWorldTimerManager().SetTimer(CircleCloseTimerHandle, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		StarCircleVFXComponent->DeactivateImmediate();
		GroundCircleVFXComponent->DeactivateImmediate();
	}), CloseSeconds, false);
}

float AWHCosmicField::GetCircleCloseSeconds() const
{
	const UNiagaraSystem* CircleSystem = StarCircleVFXComponent->GetAsset();
	if (!CircleSystem || CircleGrowSpeedParameter.IsNone())
	{
		return 0.0f;
	}
	const FNiagaraVariable Variable(FNiagaraTypeDefinition::GetFloatDef(), FName(TEXT("User.") + CircleGrowSpeedParameter.ToString()));
	const TOptional<float> GrowSpeed = CircleSystem->GetExposedParameters().GetParameterOptionalValue<float>(Variable);
	return GrowSpeed.IsSet() && GrowSpeed.GetValue() > 0.0f ? 1.0f / GrowSpeed.GetValue() : 0.0f;
}

float AWHCosmicField::GetStarFallSeconds() const
{
	const float Gravity = FMath::Max(StarGravity, KINDA_SMALL_NUMBER);
	const float MaxSpeed = FMath::Max(StarMaxSpeed, 1.0f);
	const float AccelDistance = MaxSpeed * MaxSpeed / (2.0f * Gravity);
	return StarSpawnHeight <= AccelDistance
		? FMath::Sqrt(2.0f * StarSpawnHeight / Gravity)
		: MaxSpeed / Gravity + (StarSpawnHeight - AccelDistance) / MaxSpeed;
}

bool AWHCosmicField::MoveStar(FFallingStar& Star, float DeltaSeconds)
{
	UNiagaraComponent* VFX = Star.VFX.Get();  // null on a dedicated server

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

		if (HasAuthority())
		{
			DamageAroundStarHit(Hit.ImpactPoint);
		}

		if (VFX)
		{
			VFX->SetWorldLocation(Hit.ImpactPoint);
			VFX->Deactivate();
		}
		if (StarHitVFX && GetNetMode() != NM_DedicatedServer)
		{
			if (UNiagaraComponent* HitVFX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, StarHitVFX, Hit.ImpactPoint, Hit.ImpactNormal.Rotation(), FVector(StarHitVFXScale)))
			{
				FTimerHandle Handle;
				GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(HitVFX, [HitVFX]() { HitVFX->Deactivate(); }), FMath::Max(StarHitVFXDuration, KINDA_SMALL_NUMBER), false);
			}
		}
		return false;
	}

	Star.Location = Next;
	if (VFX)
	{
		VFX->SetWorldLocation(Next);
	}

	// Nothing below (off the map): drop it once it is well past where the ground should have been
	if (Next.Z < GetActorLocation().Z - StarSpawnHeight)
	{
		if (VFX)
		{
			VFX->Deactivate();
		}
		return false;
	}
	return true;
}

void AWHCosmicField::DamageAroundStarHit(const FVector& Location)
{
	TArray<AActor*> Enemies;
	FWHCosmicStatics::GatherEnemiesInRadius(GetInstigator(), GetWorld(), Location, StarHitRadius, Enemies);
	for (AActor* Enemy : Enemies)
	{
		FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this,
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Enemy), DamageEffectClass, SourceAbilityTags, DamageId);
		FWHCosmicStatics::AddMass(GetInstigator(), Enemy, MassPerStarHit, CollapseClass, DamageEffectClass, SourceAbilityTags, bCanTriggerCollapse);
	}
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
	// With stars, the circles stay until the last one lands (Tick closes them)
	if (!StarVFX || StarCount <= 0)
	{
		CloseCircles();
	}

	if (!bBurstOnEnd)
	{
		return;
	}

	if (GetNetMode() != NM_DedicatedServer && BurstVFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, BurstVFX, GetActorLocation(), FRotator::ZeroRotator, FVector(BurstVFXScale));
	}
	if (GetNetMode() != NM_DedicatedServer && BurstSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, BurstSound, GetActorLocation(), 1.0f, 1.0f, 0.0f, FieldSoundAttenuation);
	}

	if (!HasAuthority())
	{
		return;
	}

	TArray<AActor*> Inside;
	FWHCosmicStatics::GatherEnemiesInRadius(GetInstigator(), GetWorld(), GetActorLocation(),
		BurstExplosionLevel > 0 ? GetDefault<UWHCombatSettings>()->GetExplosionRadius(BurstExplosionLevel) : BurstRadius, Inside);
	for (AActor* Actor : Inside)
	{
		FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this,
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor), DamageEffectClass, SourceAbilityTags, BurstDamageId.IsNone() ? DamageId : BurstDamageId);
		if (bCanTriggerCollapse && FWHCosmicStatics::GetMass(Actor) >= BurstCollapseMinMass)
		{
			FWHCosmicStatics::ForceCollapse(GetInstigator(), Actor, CollapseClass, DamageEffectClass, SourceAbilityTags);
		}
	}
}
