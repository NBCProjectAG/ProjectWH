#include "WHRotatingFlameTrap.h"

#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

AWHRotatingFlameTrap::AWHRotatingFlameTrap()
{
	PrimaryActorTick.bCanEverTick = true;
	EffectBounds->SetBoxExtent(FVector(40.f, 40.f, 100.f));
	EffectBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	RotationPivot = CreateDefaultSubobject<USceneComponent>(TEXT("RotationPivot"));
	RotationPivot->SetupAttachment(RootComponent);
	RotationPivot->SetRelativeLocation(FVector(0.f, 0.f, 100.f));

	ForwardMuzzle = CreateDefaultSubobject<UArrowComponent>(TEXT("ForwardMuzzle"));
	ForwardMuzzle->SetupAttachment(RotationPivot);
	ForwardMuzzle->SetHiddenInGame(true);

	BackwardMuzzle = CreateDefaultSubobject<UArrowComponent>(TEXT("BackwardMuzzle"));
	BackwardMuzzle->SetupAttachment(RotationPivot);
	BackwardMuzzle->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));
	BackwardMuzzle->SetHiddenInGame(true);

	ForwardFlameBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("ForwardFlameBounds"));
	ForwardFlameBounds->SetupAttachment(RotationPivot);
	ForwardFlameBounds->SetBoxExtent(FVector(350.f, 90.f, 100.f));
	ForwardFlameBounds->SetRelativeLocation(FVector(350.f, 0.f, 0.f));
	ForwardFlameBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	BackwardFlameBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("BackwardFlameBounds"));
	BackwardFlameBounds->SetupAttachment(RotationPivot);
	BackwardFlameBounds->SetBoxExtent(FVector(350.f, 90.f, 100.f));
	BackwardFlameBounds->SetRelativeLocation(FVector(-350.f, 0.f, 0.f));
	BackwardFlameBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AWHRotatingFlameTrap::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	const float HalfLength = FMath::Max(1.f, FlameLength) * 0.5f;
	RotationPivot->SetRelativeLocation(FVector(0.f, 0.f, FMath::Max(0.f, FlameCenterHeight)));
	const FVector Extent(HalfLength, FMath::Max(1.f, FlameHalfWidth), FMath::Max(1.f, FlameHalfHeight));
	ForwardFlameBounds->SetBoxExtent(Extent);
	ForwardFlameBounds->SetRelativeLocation(FVector(HalfLength, 0.f, 0.f));
	BackwardFlameBounds->SetBoxExtent(Extent);
	BackwardFlameBounds->SetRelativeLocation(FVector(-HalfLength, 0.f, 0.f));
}

void AWHRotatingFlameTrap::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHRotatingFlameTrap, RotationStartServerTime);
}

void AWHRotatingFlameTrap::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetTrapPhase() == EWHTrapPhase::Active && RotationStartServerTime >= 0.f)
	{
		UpdateRotation();
	}
	else if (!RotationPivot->GetRelativeRotation().IsNearlyZero())
	{
		RotationPivot->SetRelativeRotation(FRotator::ZeroRotator);
	}
}

void AWHRotatingFlameTrap::StartBehavior()
{
	SetTrapPhase(EWHTrapPhase::Warning);
	if (WarningDuration > 0.f)
	{
		GetWorldTimerManager().SetTimer(WarningTimerHandle, this,
			&AWHRotatingFlameTrap::EnterActive, WarningDuration, false);
	}
	else
	{
		EnterActive();
	}
}

void AWHRotatingFlameTrap::StopBehavior()
{
	GetWorldTimerManager().ClearTimer(WarningTimerHandle);
	GetWorldTimerManager().ClearTimer(DamageTimerHandle);
	RotationStartServerTime = -1.f;
	RotationPivot->SetRelativeRotation(FRotator::ZeroRotator);
	LastHitTimes.Reset();
}

void AWHRotatingFlameTrap::EnterActive()
{
	if (!HasAuthority())
	{
		return;
	}
	RotationStartServerTime = GetSynchronizedTime();
	SetTrapPhase(EWHTrapPhase::Active);
	UpdateRotation();
	CheckFlameContacts();
	GetWorldTimerManager().SetTimer(DamageTimerHandle, this,
		&AWHRotatingFlameTrap::CheckFlameContacts, FMath::Max(0.02f, DamageCheckInterval), true);
}

void AWHRotatingFlameTrap::UpdateRotation()
{
	const float Elapsed = FMath::Max(0.f, GetSynchronizedTime() - RotationStartServerTime);
	const float Yaw = FMath::Fmod(Elapsed * RotationSpeedDegreesPerSecond, 360.f);
	RotationPivot->SetRelativeRotation(FRotator(0.f, Yaw, 0.f));
}

void AWHRotatingFlameTrap::CheckFlameContacts()
{
	if (!HasAuthority() || GetTrapPhase() != EWHTrapPhase::Active)
	{
		return;
	}

	UpdateRotation();
	TSet<AActor*> TouchingActors;
	FCollisionObjectQueryParams ObjectTypes;
	ObjectTypes.AddObjectTypesToQuery(ECC_Pawn);
	const FCollisionQueryParams QueryParams(NAME_None, false, this);
	for (const UBoxComponent* Flame : {ForwardFlameBounds.Get(), BackwardFlameBounds.Get()})
	{
		TArray<FOverlapResult> Overlaps;
		GetWorld()->OverlapMultiByObjectType(Overlaps, Flame->GetComponentLocation(), Flame->GetComponentQuat(),
			ObjectTypes, FCollisionShape::MakeBox(Flame->GetScaledBoxExtent()), QueryParams);
		for (const FOverlapResult& Overlap : Overlaps)
		{
			if (AActor* Target = Overlap.GetActor())
			{
				TouchingActors.Add(Target);
			}
		}
	}

	const float Now = GetWorld()->GetTimeSeconds();
	for (AActor* Target : TouchingActors)
	{
		const TWeakObjectPtr<AActor> WeakTarget(Target);
		const float* LastHit = LastHitTimes.Find(WeakTarget);
		if ((!LastHit || Now - *LastHit >= FMath::Max(0.02f, HitCooldown)) && ApplyTrapEffect(Target))
		{
			LastHitTimes.Add(WeakTarget, Now);
		}
	}
}

float AWHRotatingFlameTrap::GetSynchronizedTime() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	return GameState ? GameState->GetServerWorldTimeSeconds() : (World ? World->GetTimeSeconds() : 0.f);
}
