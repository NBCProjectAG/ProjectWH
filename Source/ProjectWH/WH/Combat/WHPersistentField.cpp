#include "WHPersistentField.h"
#include "Components/SphereComponent.h"
#include "NiagaraComponent.h"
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
}

void AWHPersistentField::BeginPlay()
{
	Super::BeginPlay();

	InitialLifeSpan = FieldDuration;

	if (HasAuthority())
	{
		GetWorldTimerManager().SetTimer(TickTimerHandle, this, &AWHPersistentField::TickDamage, TickInterval, true, TickInterval);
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

		if (!FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this, TargetASC, DamageEffectClass, SourceAbilityTags))
		{
			UE_LOG(LogProjectWHGAS, Warning, TEXT("[AWHPersistentField] Damage tick skipped: Instigator ASC is null for %s!"), *GetNameSafe(GetInstigator()));
		}
	}
}
