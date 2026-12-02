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
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "WHCombatSettings.h"
#include "WH/AbilitySystem/Component/WHAugmentComponent.h"

AWHProjectile::AWHProjectile()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	// Sphere collision setup
	CollisionComponent = CreateDefaultSubobject<USphereComponent>(TEXT("SphereComp"));
	CollisionComponent->InitSphereRadius(15.0f);
	// 충돌 규칙은 프로젝트 설정의 Projectile 프로필 (벽·물체·폰은 막고, 다른 투사체는 통과)
	CollisionComponent->SetCollisionProfileName(TEXT("Projectile"));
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

void AWHProjectile::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// 서버가 강화까지 더한 단계를 스폰과 함께 보낸다 (다른 클라이언트는 시전자의 증강을 모른다)
	DOREPLIFETIME_CONDITION(AWHProjectile, SizeLevel, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AWHProjectile, bLaunchSoundMuted, COND_InitialOnly);
}

float AWHProjectile::GetSizeDiameter() const
{
	return GetDefault<UWHCombatSettings>()->GetProjectileDiameter(SizeLevel);
}

void AWHProjectile::ApplySizeLevel()
{
	const float Diameter = GetSizeDiameter();
	if (Diameter <= 0.0f)
	{
		return;
	}

	if (VFXComponent && VFXNativeDiameter > 0.0f)
	{
		VFXComponent->SetRelativeScale3D(AuthoredVFXScale * (Diameter / VFXNativeDiameter));
	}
	if (CollisionComponent && bSizeDrivesCollision)
	{
		CollisionComponent->SetSphereRadius(Diameter * 0.5f);
	}
}

void AWHProjectile::BeginPlay()
{
	Super::BeginPlay();

	// 크기 단계: 서버가 강화 증강을 더하고(복제됨), 모든 머신이 그 단계로 VFX·충돌 크기를 맞춘다
	if (VFXComponent)
	{
		AuthoredVFXScale = VFXComponent->GetRelativeScale3D();
	}
	if (HasAuthority())
	{
		const AWHCharacter* Caster = Cast<AWHCharacter>(GetInstigator());
		if (const UWHAugmentComponent* Augments = Caster ? Caster->GetAugmentComponent() : nullptr)
		{
			AppliedModifier = Augments->GetProjectileModifier(GetClass());
		}
		if (SizeLevel > 0)
		{
			SizeLevel = FMath::Max(1, SizeLevel + AppliedModifier.SizeLevelDelta);
		}
	}
	ApplySizeLevel();

	if (LaunchSound && !bLaunchSoundMuted && GetNetMode() != NM_DedicatedServer)
	{
		UGameplayStatics::PlaySoundAtLocation(this, LaunchSound, GetActorLocation(), 1.f, 1.f, 0.f, LaunchSoundAttenuation);
	}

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
				FinishImpact();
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
				if (!FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this, TargetASC, DamageEffectClass, SourceAbilityTags, DamageId))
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

		FinishImpact();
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

void AWHProjectile::FinishImpact()
{
	if (ImpactLingerSeconds <= 0.0f)
	{
		Destroy();
		return;
	}

	if (ProjectileMovementComponent)
	{
		ProjectileMovementComponent->StopMovementImmediately();
	}
	SetLifeSpan(ImpactLingerSeconds);
}

void AWHProjectile::Multicast_OnImpact_Implementation(const FHitResult& HitResult)
{
	// 남기는 동안은 각 머신에서 멈추고 VFX만 꺼서 꼬리가 자연스럽게 사라지게 한다
	if (ImpactLingerSeconds > 0.0f)
	{
		if (CollisionComponent)
		{
			CollisionComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		if (ProjectileMovementComponent)
		{
			ProjectileMovementComponent->StopMovementImmediately();
		}
		if (VFXComponent)
		{
			VFXComponent->Deactivate();
		}
	}

	// Dedicated server is headless, only clients and listen host execute cosmetic events
	if (GetNetMode() != NM_DedicatedServer)
	{
		// 결정적(시드 고정) NS는 매번 같은 모양으로 터지므로, 맞은 자리에서 시드를 정한다 (클라마다 같은 자리 = 같은 모양)
		if (UNiagaraComponent* Impact = ImpactVFX ? UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ImpactVFX, HitResult.ImpactPoint,
			GetActorRotation(), FVector(ImpactVFXScale), true, false) : nullptr)
		{
			Impact->SetRandomSeedOffset(static_cast<int32>(GetTypeHash(FIntVector(HitResult.ImpactPoint))));
			Impact->Activate();
		}
		if (SecondaryImpactVFX)
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, SecondaryImpactVFX, HitResult.ImpactPoint, FRotator::ZeroRotator, FVector(SecondaryImpactVFXScale));
		}
		if (ImpactSound)
		{
			UGameplayStatics::PlaySoundAtLocation(this, ImpactSound, HitResult.ImpactPoint, 1.f, 1.f, 0.f, ImpactSoundAttenuation);
		}
		FWHCombatStatics::PlayCameraShake(this, ImpactShakeLevel, HitResult.ImpactPoint);
		OnImpactCosmetic(HitResult);
		OnProjectileImpact(HitResult);
	}
}
