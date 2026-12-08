#include "WHCosmicCollapse.h"
#include "WHCosmicComboField.h"
#include "WHCosmicSettings.h"
#include "WHCosmicStatics.h"
#include "AbilitySystemGlobals.h"
#include "EngineUtils.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "WH/Combat/WHCombatMessageTypes.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Combat/WHCombatSettings.h"

AWHCosmicCollapse::AWHCosmicCollapse()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	VFXComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("VFXComponent"));
	VFXComponent->SetupAttachment(RootComponent);
	VFXComponent->bAutoActivate = true;
}

void AWHCosmicCollapse::Init(AActor* InCollapsedTarget, TSubclassOf<UGameplayEffect> InDamageEffectClass, const FGameplayTagContainer& InSourceAbilityTags, float InDamageScale)
{
	CollapsedTarget = InCollapsedTarget;
	DamageEffectClass = InDamageEffectClass;
	SourceAbilityTags = InSourceAbilityTags;
	DamageScale = InDamageScale;
}

void AWHCosmicCollapse::BeginPlay()
{
	Super::BeginPlay();
	SetLifeSpan(Duration + VFXLingerSeconds);

	// 복제되는 액터라 각 머신이 스스로 흔든다 (데디 서버는 PlayCameraShake가 무시)
	FWHCombatStatics::PlayCameraShake(this, StartShakeLevel, GetActorLocation());

	if (GetNetMode() != NM_DedicatedServer)
	{
		if (CollapseSound)
		{
			UGameplayStatics::PlaySoundAtLocation(this, CollapseSound, GetActorLocation(), 1.0f, 1.0f, 0.0f, SoundAttenuation);
		}
		if (PullSound)
		{
			PullAudio = UGameplayStatics::SpawnSoundAttached(PullSound, RootComponent, NAME_None, FVector::ZeroVector,
				EAttachLocation::KeepRelativeOffset, true, 1.0f, 1.0f, 0.0f, SoundAttenuation);
			SchedulePullSoundFade();
		}
	}

	if (!HasAuthority())
	{
		return;
	}

	FWHCollapsedMessageStruct CollapsedMessage;
	CollapsedMessage.Instigator = GetInstigator();
	CollapsedMessage.Target = CollapsedTarget;
	WHMessageTags::Broadcast(this, WHMessageTags::Combat_Collapsed, CollapsedMessage);

	// The collapsing enemy itself takes one hit and never counts as "touched" (its stacks are already spent)
	if (CollapsedTarget)
	{
		TouchedActors.Add(CollapsedTarget);
		FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this,
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(CollapsedTarget), DamageEffectClass, SourceAbilityTags, DamageId, DamageScale);
	}

	// 감옥 장판 안이면 안의 다른 적에게 별가루가 퍼진다. 퍼진 별가루로 새 붕괴가 생길 수 있어 장판을 먼저 모아 둔다
	TArray<AWHCosmicComboField*> Fields;
	for (TActorIterator<AWHCosmicComboField> It(GetWorld()); It; ++It)
	{
		Fields.Add(*It);
	}
	for (AWHCosmicComboField* Field : Fields)
	{
		if (IsValid(Field))
		{
			Field->OnCollapseInside(GetInstigator(), GetActorLocation(), CollapsedTarget);
		}
	}

	if (FWHCosmicStatics::GetResonance(GetInstigator()) == EWHCosmicFateType::BlackHole)
	{
		for (TActorIterator<AWHCosmicCollapse> It(GetWorld()); It; ++It)
		{
			AWHCosmicCollapse* Other = *It;
			if (Other != this && !Other->bEnded && Other->GetInstigator() == GetInstigator()
				&& FVector::Dist(Other->GetActorLocation(), GetActorLocation()) <= MergeRadius)
			{
				Other->Absorb();
				Destroy();
				return;
			}
		}
	}

	GetWorldTimerManager().SetTimer(PullTimerHandle, this, &AWHCosmicCollapse::TickPull, GetDefault<UWHCosmicSettings>()->PullTickSeconds, true);
	GetWorldTimerManager().SetTimer(EndTimerHandle, this, &AWHCosmicCollapse::EndCollapse, Duration, false);

	if (PulseInterval > 0.0f)
	{
		TickPulse();
		GetWorldTimerManager().SetTimer(PulseTimerHandle, this, &AWHCosmicCollapse::TickPulse, PulseInterval, true);
	}
}

void AWHCosmicCollapse::TickPull()
{
	TArray<AActor*> Nearby;
	FWHCosmicStatics::GatherEnemiesInRadius(GetInstigator(), GetWorld(), GetActorLocation(), PullRadius * RadiusScale, Nearby);

	// Steady pull (PullSpeed), plus the stronger yank while a pulse lasts
	const float Speed = GetWorld()->GetTimeSeconds() < PulsePullEndTime ? FMath::Max(PullSpeed, PulsePullSpeed) : PullSpeed;

	for (AActor* Actor : Nearby)
	{
		if (Speed > 0.0f)
		{
			FWHCosmicStatics::PullToward(Actor, GetActorLocation(), Speed, GetDefault<UWHCosmicSettings>()->PullTickSeconds);
		}

		bool bAlreadyTouched = false;
		TouchedActors.Add(Actor, &bAlreadyTouched);
		if (!bAlreadyTouched)
		{
			// 붕괴가 준 별가루로는 붕괴시키지 않는다 (연쇄 붕괴 방지)
			FWHCosmicStatics::AddMass(GetInstigator(), Actor, ChainMassPerTouch, GetClass(), DamageEffectClass, SourceAbilityTags, false);
		}
	}
}

void AWHCosmicCollapse::TickPulse()
{
	PulsePullEndTime = GetWorld()->GetTimeSeconds() + PulsePullSeconds;

	if (PulseDamageEffectClass)
	{
		TArray<AActor*> Nearby;
		FWHCosmicStatics::GatherEnemiesInRadius(GetInstigator(), GetWorld(), GetActorLocation(), PullRadius * RadiusScale, Nearby);
		for (AActor* Actor : Nearby)
		{
			FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this,
				UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor), PulseDamageEffectClass, FGameplayTagContainer(), PulseDamageId, DamageScale);
		}
	}

	Multicast_Pulse();
}

void AWHCosmicCollapse::Multicast_Pulse_Implementation()
{
	if (GetNetMode() != NM_DedicatedServer && PulseVFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, PulseVFX, GetActorLocation(), FRotator::ZeroRotator, FVector(RadiusScale));
	}
	FWHCombatStatics::PlayCameraShake(this, PulseShakeLevel, GetActorLocation());
}

void AWHCosmicCollapse::Absorb()
{
	RadiusScale += AbsorbScaleGain;
	Multicast_SetVFXScale(RadiusScale);
	GetWorldTimerManager().SetTimer(EndTimerHandle, this, &AWHCosmicCollapse::EndCollapse, Duration, false);
	SetLifeSpan(Duration + VFXLingerSeconds);
}

void AWHCosmicCollapse::EndCollapse()
{
	bEnded = true;
	GetWorldTimerManager().ClearTimer(PullTimerHandle);
	GetWorldTimerManager().ClearTimer(PulseTimerHandle);

	if (FWHCosmicStatics::GetResonance(GetInstigator()) == EWHCosmicFateType::Supernova)
	{
		TArray<AActor*> Nearby;
		FWHCosmicStatics::GatherEnemiesInRadius(GetInstigator(), GetWorld(), GetActorLocation(),
			(ExplosionLevel > 0 ? GetDefault<UWHCombatSettings>()->GetExplosionRadius(ExplosionLevel) : ExplosionRadius) * RadiusScale, Nearby);
		for (AActor* Actor : Nearby)
		{
			FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this,
				UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor), DamageEffectClass, SourceAbilityTags, BurstDamageId, DamageScale);
		}
		Multicast_Explode(RadiusScale);
	}

	VFXComponent->Deactivate();
	SetLifeSpan(VFXLingerSeconds);
}

void AWHCosmicCollapse::Multicast_SetVFXScale_Implementation(float Scale)
{
	VFXComponent->SetWorldScale3D(FVector(Scale));
	// 흡수되면 끌어당김이 Duration만큼 다시 이어진다
	SchedulePullSoundFade();
}

void AWHCosmicCollapse::SchedulePullSoundFade()
{
	if (!PullAudio)
	{
		return;
	}
	GetWorldTimerManager().SetTimer(PullSoundFadeTimerHandle, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (PullAudio)
		{
			PullAudio->FadeOut(PullSoundFadeOutSeconds, 0.0f);
		}
	}), Duration, false);
}

void AWHCosmicCollapse::Multicast_Explode_Implementation(float Scale)
{
	if (GetNetMode() != NM_DedicatedServer && ExplosionVFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ExplosionVFX, GetActorLocation(), FRotator::ZeroRotator, FVector(Scale));
	}
}
