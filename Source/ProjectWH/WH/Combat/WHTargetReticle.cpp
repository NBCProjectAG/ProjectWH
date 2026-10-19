#include "WHTargetReticle.h"
#include "NiagaraComponent.h"

AWHTargetReticle::AWHTargetReticle()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;

	VFXComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("VFXComponent"));
	RootComponent = VFXComponent;
	VFXComponent->bAutoActivate = true;
}

void AWHTargetReticle::Confirm()
{
	OnConfirmed();
	ApplyRadius();  // OnConfirmed may swap the NS, which drops the size
	SetLifeSpan(ConfirmEffectLifetime);
}

void AWHTargetReticle::SetRadius(float InRadius)
{
	Radius = InRadius;
	ApplyRadius();
}

void AWHTargetReticle::ApplyRadius()
{
	if (!RadiusParameter.IsNone() && Radius > 0.0f)
	{
		VFXComponent->SetVariableFloat(RadiusParameter, Radius * SizePerRadius);
	}
}
