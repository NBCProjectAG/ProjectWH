#include "WHCosmicWormholeField.h"
#include "WHCosmicCollapse.h"
#include "WHCosmicStatics.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/AudioComponent.h"
#include "Components/SphereComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Net/UnrealNetwork.h"
#include "WH/Combat/WHCombatStatics.h"

AWHCosmicWormholeField::AWHCosmicWormholeField()
{
	// 피해는 별조각이 준다
	bDamageOnTick = false;
}

void AWHCosmicWormholeField::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWHCosmicWormholeField, Targets);
}

void AWHCosmicWormholeField::BeginPlay()
{
	// 장판 길이 = 마지막 별조각이 맞을 때까지 (Super가 수명·끝 타이머를 이걸로 잡는다)
	FieldDuration = StrikeLeadSeconds + StrikeFallSeconds + StrikeInterval * (StrikeCount - 1);

	Super::BeginPlay();

	if (HasAuthority())
	{
		if (ActivationDelay > 0.0f)
		{
			GetWorldTimerManager().SetTimer(LockTimerHandle, this, &AWHCosmicWormholeField::LockTargets, ActivationDelay, false);
		}
		else
		{
			LockTargets();
		}
	}
}

void AWHCosmicWormholeField::LockTargets()
{
	TArray<AActor*> Enemies;
	FWHCosmicStatics::GatherEnemiesInRadius(GetInstigator(), GetWorld(), GetActorLocation(), CollisionComponent->GetScaledSphereRadius(), Enemies);

	const FVector Center = GetActorLocation();
	Enemies.Sort([&Center](const AActor& A, const AActor& B)
	{
		return FVector::DistSquared2D(A.GetActorLocation(), Center) < FVector::DistSquared2D(B.GetActorLocation(), Center);
	});
	for (AActor* Enemy : Enemies)
	{
		if (MaxTargets > 0 && Targets.Num() >= MaxTargets)
		{
			break;
		}
		if (!IsTargetDead(Enemy))
		{
			Targets.Add(Enemy);
		}
	}

	if (GetNetMode() != NM_DedicatedServer)
	{
		SyncWormholes();
	}

	if (!Targets.IsEmpty())
	{
		GetWorldTimerManager().SetTimer(StrikeTimerHandle, this, &AWHCosmicWormholeField::ServerStrike, StrikeInterval, true,
			FMath::Max(StrikeLeadSeconds + StrikeFallSeconds, KINDA_SMALL_NUMBER));
	}
}

void AWHCosmicWormholeField::ServerStrike()
{
	if (++StrikesDone >= StrikeCount)
	{
		GetWorldTimerManager().ClearTimer(StrikeTimerHandle);
	}

	const int32 TargetCount = Targets.Num();
	for (int32 i = Targets.Num() - 1; i >= 0; --i)
	{
		AActor* Target = Targets[i];
		if (Target && !IsTargetDead(Target))
		{
			UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
			if (TargetASC && !FWHCombatStatics::IsInvulnerable(TargetASC))
			{
				FWHCombatStatics::ApplyMagicDamage(GetInstigator(), this, TargetASC, DamageEffectClass, SourceAbilityTags, DamageId);
				FWHCosmicStatics::AddMass(GetInstigator(), Target, MassPerStrike, CollapseClass, DamageEffectClass, SourceAbilityTags, false);
				if (StaggerSeconds > 0.0f)
				{
					FWHCombatStatics::ApplyStagger(GetInstigator(), TargetASC, StaggerSeconds, StaggerImpulseLevel);
				}
			}
		}

		// 이번 발에 죽었거나 이미 죽은 타겟은 빼서 마법진을 닫게 한다
		if (!IsValid(Target) || IsTargetDead(Target))
		{
			Targets.RemoveAt(i);
		}
	}

	if (Targets.Num() != TargetCount && GetNetMode() != NM_DedicatedServer)
	{
		SyncWormholes();
	}
}

bool AWHCosmicWormholeField::IsTargetDead(const AActor* Target) const
{
	const UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
	return !TargetASC || (TargetDeadTag.IsValid() && TargetASC->HasMatchingGameplayTag(TargetDeadTag));
}

void AWHCosmicWormholeField::OnRep_Targets()
{
	SyncWormholes();
}

void AWHCosmicWormholeField::SyncWormholes()
{
	// 빠진 타겟 → 닫는다. 떨어지던 조각 이미터는 Inactive Response = Kill(바로 사라짐),
	// 마법진·폭발은 Complete(마저). 마법진은 끝날 때처럼 WormholeLingerSeconds 뒤 다 닫히게 닫힘 나이를 당긴다
	for (auto It = Wormholes.CreateIterator(); It; ++It)
	{
		if (!Targets.Contains(It.Key().Get()))
		{
			FWormhole& Wormhole = It.Value();
			GetWorldTimerManager().ClearTimer(Wormhole.HitStartTimer);
			GetWorldTimerManager().ClearTimer(Wormhole.FallSoundTimer);
			for (const TWeakObjectPtr<UAudioComponent>& Sound : Wormhole.FallSounds)
			{
				if (Sound.IsValid())
				{
					Sound->FadeOut(StrikeFallSoundFadeOutSeconds, 0.0f);
				}
			}
			if (Wormhole.Portal.IsValid())
			{
				const float PortalAge = GetWorld()->GetTimeSeconds() - Wormhole.PortalStartTime;
				Wormhole.Portal->SetVariableFloat(WormholeCloseAgeParameter,
					FMath::Min(PortalAge + WormholeLingerSeconds, FieldDuration + WormholeLingerSeconds));
			}
			for (const TWeakObjectPtr<UNiagaraComponent>& VFX : { Wormhole.Portal, Wormhole.Hit })
			{
				if (VFX.IsValid())
				{
					VFX->Deactivate();
				}
			}
			It.RemoveCurrent();
		}
	}

	// 새 타겟 → 머리 위에 마법진, 머리 꼭대기에 폭발. 별조각 타이밍은 NS 안에서, 값은 서버 피해와 같은 데이터
	for (AActor* Target : Targets)
	{
		if (!Target || Wormholes.Contains(Target))
		{
			continue;
		}

		const float HeadTopZ = Target->GetSimpleCollisionHalfHeight();
		auto Spawn = [this, Target](UNiagaraSystem* System, float Z, float Scale) -> UNiagaraComponent*
		{
			UNiagaraComponent* VFX = System ? UNiagaraFunctionLibrary::SpawnSystemAttached(System, Target->GetRootComponent(), NAME_None,
				FVector(0.0f, 0.0f, Z), FRotator::ZeroRotator, FVector(Scale), EAttachLocation::KeepRelativeOffset, true,
				ENCPoolMethod::None, false) : nullptr;
			if (VFX)
			{
				// 타겟이 돌아도 하늘에 똑바로
				VFX->SetUsingAbsoluteRotation(true);
				VFX->SetWorldRotation(FRotator::ZeroRotator);
				VFX->SetVariableInt(StrikeCountParameter, StrikeCount);
				VFX->SetVariableFloat(StrikeIntervalParameter, StrikeInterval);
				VFX->SetVariableFloat(StrikeFallSecondsParameter, StrikeFallSeconds);
				VFX->SetVariableFloat(StrikeLeadSecondsParameter, StrikeLeadSeconds);
			}
			return VFX;
		};

		FWormhole Wormhole;
		if (UNiagaraComponent* Portal = Spawn(WormholeVFX, HeadTopZ + WormholeHeightAboveHead, WormholeVFXScale))
		{
			// 로컬 공간 NS라 컴포넌트 크기만큼 늘어난다 → 속도는 크기로 나눠 넘긴다
			const float FallSpeed = WormholeHeightAboveHead / FMath::Max(StrikeFallSeconds, KINDA_SMALL_NUMBER) / WormholeVFXScale;
			Portal->SetVariableVec3(StrikeFallVelocityParameter, FVector(0.0f, 0.0f, -FallSpeed));
			Portal->SetVariableFloat(WormholeLifetimeParameter, FieldDuration + WormholeLingerSeconds);
			Portal->SetVariableFloat(WormholeCloseAgeParameter, FieldDuration + WormholeLingerSeconds);
			Portal->Activate(true);
			if (PortalOpenSound)
			{
				UGameplayStatics::PlaySoundAtLocation(this, PortalOpenSound, Portal->GetComponentLocation(), 1.0f, 1.0f, 0.0f, FieldSoundAttenuation);
			}
			Wormhole.Portal = Portal;
			Wormhole.PortalStartTime = GetWorld()->GetTimeSeconds();

			// 발마다 조각이 떨어지기 시작하는 순간 (NS와 같은 값: 펼침 뒤 첫 조각, 그 뒤 간격마다)
			if (StrikeFallSound && StrikeCount > 0)
			{
				const TWeakObjectPtr<AActor> WeakTarget = Target;
				GetWorldTimerManager().SetTimer(Wormhole.FallSoundTimer, FTimerDelegate::CreateWeakLambda(this, [this, WeakTarget]()
				{
					FWormhole* Found = Wormholes.Find(WeakTarget);
					if (!Found || !Found->Portal.IsValid())
					{
						return;
					}
					// 소리가 발 간격보다 길어 여러 개가 겹친다 → 타겟이 죽으면 끌 수 있게 잡아 둔다
					Found->FallSounds.RemoveAll([](const TWeakObjectPtr<UAudioComponent>& Sound) { return !Sound.IsValid(); });
					Found->FallSounds.Add(UGameplayStatics::SpawnSoundAtLocation(this, StrikeFallSound, Found->Portal->GetComponentLocation(),
						FRotator::ZeroRotator, 1.0f, FMath::FRandRange(StrikeFallSoundPitchMin, StrikeFallSoundPitchMax), 0.0f, FieldSoundAttenuation));
					if (++Found->FallSoundsPlayed >= StrikeCount)
					{
						GetWorldTimerManager().ClearTimer(Found->FallSoundTimer);
					}
				}), StrikeInterval, true, StrikeLeadSeconds);
			}
		}
		if (UNiagaraComponent* Hit = Spawn(StrikeHitVFX, HeadTopZ, StrikeHitVFXScale))
		{
			// 폭발 NS는 발마다 루프 시작에 터진다 → 첫 조각이 닿는 순간(펼침 + 낙하)에 켠다.
			// 간격이 낙하 시간보다 짧아도(조각 여러 개가 동시에 떨어지는 중) 발마다 맞는다
			const float HitStartSeconds = StrikeLeadSeconds + StrikeFallSeconds;
			if (HitStartSeconds > 0.0f)
			{
				GetWorldTimerManager().SetTimer(Wormhole.HitStartTimer, FTimerDelegate::CreateWeakLambda(Hit, [Hit]()
				{
					Hit->Activate(true);
				}), HitStartSeconds, false);
			}
			else
			{
				Hit->Activate(true);
			}
			Wormhole.Hit = Hit;
		}
		Wormholes.Add(Target, Wormhole);
	}

	// 첫 마법진이 열릴 때 한 번: 첫 조각이 닿는 순간부터 발마다 흔든다
	if (StrikeShakeLevel > 0 && !Wormholes.IsEmpty() && ShakesDone == 0 && !GetWorldTimerManager().IsTimerActive(ShakeTimerHandle))
	{
		GetWorldTimerManager().SetTimer(ShakeTimerHandle, this, &AWHCosmicWormholeField::PlayStrikeShake, StrikeInterval, true,
			FMath::Max(StrikeLeadSeconds + StrikeFallSeconds, KINDA_SMALL_NUMBER));
	}
}

void AWHCosmicWormholeField::PlayStrikeShake()
{
	// 타겟이 다 죽어 마법진이 없으면 그만
	if (Wormholes.IsEmpty() || ++ShakesDone >= StrikeCount)
	{
		GetWorldTimerManager().ClearTimer(ShakeTimerHandle);
	}
	if (!Wormholes.IsEmpty())
	{
		FWHCombatStatics::PlayCameraShake(this, StrikeShakeLevel, GetActorLocation());
	}
}
