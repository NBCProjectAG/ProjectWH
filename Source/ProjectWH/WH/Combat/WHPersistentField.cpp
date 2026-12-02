#include "WHPersistentField.h"
#include "Components/SphereComponent.h"
#include "NiagaraComponent.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "WH/Characters/WHCharacter.h"
#include "WHCombatStatics.h"
#include "ProjectWH.h"

AWHPersistentField::AWHPersistentField()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	CollisionComponent = CreateDefaultSubobject<USphereComponent>(TEXT("SphereComp"));
	CollisionComponent->InitSphereRadius(200.0f);
	CollisionComponent->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	CollisionComponent->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	RootComponent = CollisionComponent;

	VFXComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("VFXComponent"));
	VFXComponent->SetupAttachment(RootComponent);
	VFXComponent->bAutoActivate = true;

	WindupVFXComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("WindupVFXComponent"));
	WindupVFXComponent->SetupAttachment(RootComponent);
	WindupVFXComponent->bAutoActivate = false;
}

float AWHPersistentField::GetDefaultFieldRadius() const
{
	return CollisionComponent->GetUnscaledSphereRadius() * FieldScale;
}

void AWHPersistentField::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// Arrives with the spawn bunch, before the client's BeginPlay, so clients run the same windup
	DOREPLIFETIME_CONDITION(AWHPersistentField, ActivationDelay, COND_InitialOnly);
}

void AWHPersistentField::BeginPlay()
{
	Super::BeginPlay();

	// Hit area and both VFX grow together, keeping the BP's authored radius/scales as the 1x baseline
	if (!FMath::IsNearlyEqual(FieldScale, 1.0f))
	{
		CollisionComponent->SetSphereRadius(CollisionComponent->GetUnscaledSphereRadius() * FieldScale);
		VFXComponent->SetRelativeScale3D(VFXComponent->GetRelativeScale3D() * FieldScale);
		WindupVFXComponent->SetRelativeScale3D(WindupVFXComponent->GetRelativeScale3D() * FieldScale);
	}

	// Super::BeginPlay already consumed InitialLifeSpan, so the lifespan has to be set directly.
	// Damage stops on time, but the actor lingers a little so the main VFX can dissolve instead of popping out.
	SetLifeSpan(ActivationDelay + FieldDuration + VFXFadeOutTime);

	if (FieldSound && GetNetMode() != NM_DedicatedServer)
	{
		FieldAudioComponent = UGameplayStatics::SpawnSoundAttached(FieldSound, RootComponent, NAME_None, FVector::ZeroVector,
			EAttachLocation::KeepRelativeOffset, true, 1.f, 1.f, 0.f, FieldSoundAttenuation);
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (StartSound)
		{
			UGameplayStatics::PlaySoundAtLocation(this, StartSound, GetActorLocation(), 1.f, 1.f, 0.f, FieldSoundAttenuation);
		}
		if (CloseSound)
		{
			const float Lead = ActivationDelay + FieldDuration + CloseSoundDelay - CloseSoundHitTime;
			if (Lead > 0.0f)
			{
				FTimerHandle CloseSoundTimerHandle;
				GetWorldTimerManager().SetTimer(CloseSoundTimerHandle, FTimerDelegate::CreateWeakLambda(this, [this]()
				{
					UGameplayStatics::PlaySoundAtLocation(this, CloseSound, GetActorLocation(), 1.f, 1.f, 0.f, FieldSoundAttenuation);
				}), Lead, false);
			}
			else
			{
				UGameplayStatics::PlaySoundAtLocation(this, CloseSound, GetActorLocation(), 1.f, 1.f, -Lead, FieldSoundAttenuation);
			}
		}
	}

	FTimerHandle EndTimerHandle;
	GetWorldTimerManager().SetTimer(EndTimerHandle, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		GetWorldTimerManager().ClearTimer(TickTimerHandle);
		VFXComponent->Deactivate();
		if (FieldAudioComponent)
		{
			FieldAudioComponent->FadeOut(VFXFadeOutTime, 0.f);
		}
		OnFieldEnded();
	}), ActivationDelay + FieldDuration, false);

	if (ActivationDelay <= 0.0f)
	{
		if (HasAuthority() && bDamageOnTick)
		{
			GetWorldTimerManager().SetTimer(TickTimerHandle, this, &AWHPersistentField::TickDamage, TickInterval, true, TickInterval);
		}
		return;
	}

	// Runs on every machine (the field replicates) so clients swap the VFX themselves
	VFXComponent->DeactivateImmediate();
	WindupVFXComponent->Activate(true);
	GetWorldTimerManager().SetTimer(ActivationTimerHandle, this, &AWHPersistentField::ActivateField, ActivationDelay, false);
}

void AWHPersistentField::ActivateField()
{
	WindupVFXComponent->Deactivate();
	VFXComponent->Activate(true);

	if (HasAuthority() && bDamageOnTick)
	{
		TickDamage();
		GetWorldTimerManager().SetTimer(TickTimerHandle, this, &AWHPersistentField::TickDamage, TickInterval, true);
	}
}

bool AWHPersistentField::IsFriendlyTarget(const AActor* TargetActor) const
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

		if (InstigatorTeam.IsValid() && TargetTeam.IsValid() && InstigatorTeam.MatchesTagExact(TargetTeam))
		{
			return true;
		}
	}

	return false;
}

void AWHPersistentField::TickDamage()
{
	if (!HasAuthority() || !DamageEffectClass)
	{
		return;
	}

	OnServerDamageTick();

	TArray<AActor*> OverlappingActors;
	CollisionComponent->GetOverlappingActors(OverlappingActors, APawn::StaticClass());

	for (AActor* Target : OverlappingActors)
	{
		if (!Target || Target == GetInstigator() || IsFriendlyTarget(Target))
		{
			continue;
		}

		UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
		if (!TargetASC || FWHCombatStatics::IsInvulnerable(TargetASC))
		{
			continue;
		}

		if (!FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this, TargetASC, DamageEffectClass, SourceAbilityTags, DamageId))
		{
			UE_LOG(LogProjectWHGAS, Warning, TEXT("[AWHPersistentField] Damage tick skipped: Instigator ASC is null for %s!"), *GetNameSafe(GetInstigator()));
		}

		OnServerTickTarget(Target);
	}
}
