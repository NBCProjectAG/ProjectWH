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
	SetLifeSpan(ConfirmEffectLifetime);
}
