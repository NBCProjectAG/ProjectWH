#include "WHZombieDiveImpact.h"
#include "WHSuicideZombieDeathComponent.h"
#include "Components/SkeletalMeshComponent.h"


#include "WH/Monster/WHMonsterCharacterBase.h"

void UWHZombieDiveImpact::Notify(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation,
    const FAnimNotifyEventReference& EventReference)
{
    Super::Notify(Mesh, Animation, EventReference);
    auto* Zombie = Mesh ? Cast<AWHMonsterCharacterBase>(Mesh->GetOwner()) : nullptr;
    if (!Zombie || !Zombie->HasAuthority() || Zombie->IsDead()) return;
    auto* Explosion = Zombie->FindComponentByClass<UWHSuicideZombieDeathComponent>();
    if (Explosion) Explosion->OnDiveImpact();
}
