#include "WHChampionAnimInstance.h"
#include "GameFramework/Pawn.h"

void UWHChampionAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
    Super::NativeUpdateAnimation(DeltaSeconds);
    const APawn* Pawn = TryGetPawnOwner();
    if (!Pawn) return;
    const FVector Velocity = Pawn->GetVelocity();
    if (Velocity.SizeSquared2D() < 1.f) return;
    // 메시의 -90도 보정이 아니라 캡슐의 전방을 기준으로 계산
    // 서버와 클라이언트가 각자의 이동 속도로 계산하므로 별도 복제 변수는 필요 없음
    const FVector Local = Pawn->GetActorRotation().UnrotateVector(Velocity);
    MovementDirection = FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X));
}
