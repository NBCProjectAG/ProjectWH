#include "WHBansheePullComponent.h"
#include "WHBansheeBlackOrb.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"

UWHBansheePullComponent::UWHBansheePullComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick = false;
}
void UWHBansheePullComponent::BeginPlay()
{
    Super::BeginPlay();
    if (auto* C = Cast<ACharacter>(GetOwner()))
        C->OnCharacterMovementUpdated.AddUniqueDynamic(this, &ThisClass::AfterMovement);
}
void UWHBansheePullComponent::AddSource(ACharacter* C, AWHBansheeBlackOrb* Orb)
{
    if (!IsValid(C) || !IsValid(Orb) || !C->HasAuthority()) return;
    auto* Pull = C->FindComponentByClass<UWHBansheePullComponent>();
    if (!Pull)
    {
        Pull = NewObject<UWHBansheePullComponent>(C);
        Pull->RegisterComponent();
    }
    if (!Pull->Sources.Contains(Orb))
    {
        Pull->Sources.Add(Orb);
        C->ForceNetUpdate();
    }
}
void UWHBansheePullComponent::RemoveSource(ACharacter* C, AWHBansheeBlackOrb* Orb)
{
    if (!IsValid(C)) return;
    if (auto* Pull = C->FindComponentByClass<UWHBansheePullComponent>())
        if (Pull->Sources.Remove(Orb)) C->ForceNetUpdate();
}
void UWHBansheePullComponent::AfterMovement(float Dt, FVector OldLocation, FVector OldVelocity)
{
    auto* C = Cast<ACharacter>(GetOwner());
    // 관전 클라이언트는 서버 위치 복제만 사용한다. 서버와 소유 클라이언트에서만 계산한다.
    if (!C || (!C->HasAuthority() && !C->IsLocallyControlled()) || Dt <= 0.f) return;
    auto* Move = C->GetCharacterMovement();
    if (!Move || !Move->IsActive() || Move->MovementMode == MOVE_None) return;
    FVector Offset = FVector::ZeroVector;
    for (const auto& Orb : Sources)
        if (IsValid(Orb)) Offset += Orb->CalculatePullOffset(C, Dt);
    if (Offset.IsNearlyZero()) return;
    // 모션의 이동/속도/입력은 그대로 두고 흡입분만 더한다. 캡슐 Sweep으로 벽 앞에서 멈춘다.
    // 별도 Tick 대신 이동 알림을 사용해 클라이언트 이동 재생에서도 같은 순서로 처리한다.
    FHitResult Hit;
    C->AddActorWorldOffset(Offset, true, &Hit, ETeleportType::None);
}
void UWHBansheePullComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (auto* C = Cast<ACharacter>(GetOwner()))
        C->OnCharacterMovementUpdated.RemoveDynamic(this, &ThisClass::AfterMovement);
    Sources.Reset();
    Super::EndPlay(Reason);
}
void UWHBansheePullComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHBansheePullComponent, Sources);
}

