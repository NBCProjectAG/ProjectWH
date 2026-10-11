#include "WHArcherAnimInstance.h"
#include "GameFramework/Pawn.h"

void UWHArcherAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
    Super::NativeUpdateAnimation(DeltaSeconds);
    const APawn* Pawn = TryGetPawnOwner();
    if (!Pawn || Pawn->GetVelocity().SizeSquared2D() < 1.f)
    {
        MovementDirection = 0.f;
        return;
    }
    const FVector LocalVelocity = FRotator(0.f, Pawn->GetActorRotation().Yaw, 0.f).UnrotateVector(Pawn->GetVelocity());
    MovementDirection = FMath::RadiansToDegrees(FMath::Atan2(LocalVelocity.Y, LocalVelocity.X));
}
