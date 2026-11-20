#include "WHBansheePullComponent.h"
#include "WHBansheeBlackOrb.h"
#include "WHBansheeCursedRain.h"
#include "GameFramework/GameStateBase.h"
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
const FWHRainHand* UWHBansheePullComponent::FindHand(ACharacter* C, const AWHBansheeCursedRain* Rain)
{
    const auto* Pull = C->FindComponentByClass<UWHBansheePullComponent>();
    return Pull ? Pull->RainHands.FindByPredicate([Rain](const FWHRainHand& Hand){ return Hand.Rain == Rain; }) : nullptr;
}
void UWHBansheePullComponent::RegisterHand(ACharacter* C, AWHBansheeCursedRain* Rain, double PullStartsAt)
{
    if (FindHand(C, Rain)) return;
    auto* Pull = C->FindComponentByClass<UWHBansheePullComponent>();
    if (!Pull)
    {
        Pull = NewObject<UWHBansheePullComponent>(C);
        Pull->RegisterComponent();
    }
    const FVector Center = Rain->GetActorLocation();
    FVector Offset = C->GetActorLocation() - C->GetActorRightVector()*55.f - Center;
    Offset.Z = 0.f;
    FVector Anchor = Center + Offset.GetClampedToMaxSize(Rain->Radius - 10.f);
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(RainFirstHand), false, C);
    Params.AddIgnoredActor(Rain);
    if (C->GetWorld()->LineTraceSingleByObjectType(Hit, Anchor+FVector(0,0,120), Anchor-FVector(0,0,250), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
        Anchor.Z = Hit.ImpactPoint.Z;
    Anchor.Z -= 2.f;
    auto& Hand = Pull->RainHands.AddDefaulted_GetRef();
    Hand.Rain = Rain;
    Hand.Anchor = Anchor;
    Hand.PullStartsAt = PullStartsAt;
    C->ForceNetUpdate();
}
void UWHBansheePullComponent::ReleaseHand(ACharacter* C, AWHBansheeCursedRain* Rain)
{
    if (auto* Pull = C->FindComponentByClass<UWHBansheePullComponent>())
        if (Pull->RainHands.RemoveAll([Rain](const FWHRainHand& Hand){return Hand.Rain == Rain;})) C->ForceNetUpdate();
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
    if (!RainHands.IsEmpty())
    {
        const auto* GS = GetWorld()->GetGameState();
        const double Now = GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
        for (const auto& Hand : RainHands)
        {
            const auto* Rain = Hand.Rain.Get();
            if (!IsValid(Rain) || Now < Hand.PullStartsAt || !Rain->IsLegWrapActiveFor(C)) continue;
            FVector Toward = Hand.Anchor - C->GetActorLocation();
            Toward.Z = 0.f;
            Offset += Toward.GetClampedToMaxSize(Rain->FirstHandPullSpeed * Dt);
        }
    }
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
    DOREPLIFETIME(UWHBansheePullComponent, RainHands);
}

