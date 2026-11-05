#include "WHZombieRestPoseComponent.h"
#include "WH/Monster/AI/WHMonsterAIController.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"

UWHZombieRestPoseComponent::UWHZombieRestPoseComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickInterval = 0.1f;
}

void UWHZombieRestPoseComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHZombieRestPoseComponent, bHasSpottedPlayer);
}

void UWHZombieRestPoseComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    auto* Zombie = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Zombie || !RestPose) return;
    if (Zombie->HasAuthority() && !bHasSpottedPlayer)
    {
        const auto* AI = Cast<AWHMonsterAIController>(Zombie->GetController());

        if (AI && IsValid(AI->GetCombatTarget()))
        {
            bHasSpottedPlayer = true;
            Zombie->ForceNetUpdate();
        }
    }

    if (GetNetMode() == NM_DedicatedServer) return;
    auto* Anim = Zombie->GetMesh()->GetAnimInstance();
    if (!Anim) return;
    const bool bResting = !bHasSpottedPlayer && !Zombie->IsDead()
        && Zombie->GetCharacterMovement()->IsMovingOnGround()
        && Zombie->GetVelocity().SizeSquared2D() < FMath::Square(3.f);
    if (!bResting)
    {
        // 공격이나 피격이 먼저 시작됐어도 우리가 재생한 대기 자세만 풀어준다.
        if (RestMontage && Anim->Montage_IsActive(RestMontage))
            Anim->Montage_Stop(0.18f, RestMontage);
        RestMontage = nullptr;
    }
    else if (!Anim->IsAnyMontagePlaying())
    {
        RestMontage = Anim->PlaySlotAnimationAsDynamicMontage(RestPose, TEXT("DefaultSlot"), 0.18f, 0.18f, 1.f, MAX_int32);
    }
}
