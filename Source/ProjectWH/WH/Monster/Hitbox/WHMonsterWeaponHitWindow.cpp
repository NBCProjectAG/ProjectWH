#include "WHMonsterWeaponHitWindow.h"
#include "WHMonsterWeaponHitbox.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"

void UWHMonsterWeaponHitWindow::NotifyBegin(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation, float Duration, const FAnimNotifyEventReference& EventReference)
{
    if (!Mesh || !Mesh->GetOwner()) return;
    TInlineComponentArray<UWHMonsterWeaponHitbox*> Hitboxes(Mesh->GetOwner());
    for (auto* Box : Hitboxes)
        if (HitboxId.IsNone() || Box->HitboxId == HitboxId) Box->OpenWindow();
}

void UWHMonsterWeaponHitWindow::NotifyEnd(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
    if (!Mesh || !Mesh->GetOwner()) return;
    TInlineComponentArray<UWHMonsterWeaponHitbox*> Hitboxes(Mesh->GetOwner());
    for (auto* Box : Hitboxes)
        if ((HitboxId.IsNone() || Box->HitboxId == HitboxId) && Box->IsHitWindowOpen())
        {
            Box->CloseWindow();
            Box->OnWindowFinished.Broadcast();
        }
}
