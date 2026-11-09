#include "WHGhoulAnimInstance.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimMontage.h"

void UWHGhoulAnimInstance::NativeInitializeAnimation()
{
    Super::NativeInitializeAnimation();
    bWasFalling = false;
    bPlayingFallLoop = false;
}

void UWHGhoulAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
    Super::NativeUpdateAnimation(DeltaSeconds);
    const ACharacter* Character = Cast<ACharacter>(TryGetPawnOwner());
    if (!Character)
    {
        return;
    }

    const bool bFalling = Character->GetCharacterMovement()->IsFalling();
    const bool bRising = Character->GetVelocity().Z > 0.f;
    if (bFalling && !bWasFalling && bRising && JumpMontage)
    {
        Montage_Play(JumpMontage);
    }
    // 단차에서 바로 떨어지는 경우에도 낙하 루프로 진입한다.
    if (bFalling && !bRising && !bPlayingFallLoop && FallLoopMontage)
    {
        if (Montage_Play(FallLoopMontage) > 0.f)
        {
            Montage_SetNextSection(TEXT("Default"), TEXT("Default"), FallLoopMontage);
            bPlayingFallLoop = true;
        }
    }
    if (!bFalling && bWasFalling)
    {
        if (LandMontage)
        {
            Montage_Play(LandMontage);
        }
        bPlayingFallLoop = false;
    }
    bWasFalling = bFalling;
}
