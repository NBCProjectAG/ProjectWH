#include "WHFlameJetTrap.h"

#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"

AWHFlameJetTrap::AWHFlameJetTrap()
{
	FlameOrigin = CreateDefaultSubobject<USceneComponent>(TEXT("FlameOrigin"));
	SetRootComponent(FlameOrigin);
	EffectBounds->SetupAttachment(FlameOrigin);
	EffectBounds->SetRelativeLocation(FVector(350.f, 0.f, 0.f));
	EffectBounds->SetBoxExtent(FVector(350.f, 90.f, 100.f));

	FlameMuzzle = CreateDefaultSubobject<UArrowComponent>(TEXT("FlameMuzzle"));
	FlameMuzzle->SetupAttachment(FlameOrigin);
	FlameMuzzle->SetHiddenInGame(true);
	WarningDuration = 1.f;
	ActiveDuration = 2.f;
	CooldownDuration = 2.f;
	bRepeatDamageWhileActive = true;
	DamageInterval = 0.5f;
	bLoop = true;
}

void AWHFlameJetTrap::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	const float HalfLength = FMath::Max(1.f, FlameLength) * 0.5f;
	EffectBounds->SetBoxExtent(FVector(HalfLength, FMath::Max(1.f, FlameHalfWidth), FMath::Max(1.f, FlameHalfHeight)));
	EffectBounds->SetRelativeLocation(FVector(HalfLength, 0.f, 0.f));
}
