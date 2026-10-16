#include "WHSpikeTrap.h"

#include "Components/BoxComponent.h"

AWHSpikeTrap::AWHSpikeTrap()
{
	EffectBounds->SetBoxExtent(FVector(150.f, 150.f, 90.f));
	WarningDuration = 0.8f;
	ActiveDuration = 0.75f;
	CooldownDuration = 2.f;
	bRepeatDamageWhileActive = true;
	bDamageOncePerActivation = true;
	DamageInterval = 0.1f;
	bLoop = true;
}
