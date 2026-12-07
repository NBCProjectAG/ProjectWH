#include "WHChampionPushComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/RootMotionSource.h"
#include "Net/UnrealNetwork.h"
#include "Engine/World.h"
#include "WH/Combat/WHCombatStatics.h"

UWHChampionPushComponent::UWHChampionPushComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

float UWHChampionPushComponent::ServerTime() const
{
    const auto* GS = GetWorld()->GetGameState();
    return GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

void UWHChampionPushComponent::PushToChargeRange(ACharacter* Victim, ACharacter* Boss, float MinDistance, float Speed)
{
    if (!IsValid(Victim) || !IsValid(Boss) || !Victim->HasAuthority() || Speed <= 0.f) return;
    FVector Away = Victim->GetActorLocation() - Boss->GetActorLocation();
    Away.Z = 0.f;
    const float Distance = Away.Size();
    if (Distance >= MinDistance || !Away.Normalize()) return;
    PushToLocation(Victim, Boss->GetActorLocation() + Away * MinDistance, (MinDistance - Distance) / Speed);
}

void UWHChampionPushComponent::PushToLocation(ACharacter* Victim, FVector Goal, float Duration)
{
    if (!IsValid(Victim) || !Victim->HasAuthority() || Duration <= 0.f) return;
    auto* Push = Victim->FindComponentByClass<UWHChampionPushComponent>();
    if (!Push)
    {
        Push = NewObject<UWHChampionPushComponent>(Victim);
        Push->RegisterComponent();
    }
    Push->ClearLocalPush();
    Push->PushState.bActive = true;
    Push->PushState.Goal = Goal;
    Push->PushState.Goal.Z = Victim->GetActorLocation().Z;
    Push->PushState.Duration = FMath::Max(.05f, Duration);
    Push->PushState.StartedAt = Push->ServerTime();
    Push->OnRep_PushState();
    Victim->ForceNetUpdate();
}

void UWHChampionPushComponent::OnRep_PushState()
{
    ClearLocalPush();
    auto* Character = Cast<ACharacter>(GetOwner());
    const float Remaining = PushState.StartedAt + PushState.Duration - ServerTime();
    if (!PushState.bActive || !Character || Remaining <= 0.f) return;
    auto* Move = Character->GetCharacterMovement();
    auto* Anim = Character->GetMesh()->GetAnimInstance();
    if (!Move || !Anim || !Move->IsActive()) return;
    SavedAnim = Anim;
    SavedRootMotionMode = static_cast<uint8>(Anim->RootMotionMode.GetValue());
    Anim->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
    bApplied = true;
    // 서버와 소유 클라이언트는 같은 도착점을 향해 이동. 관전 클라이언트는 위치 복제를 사용
    if (Character->HasAuthority() || Character->IsLocallyControlled())
    {
        auto Motion = MakeShared<FRootMotionSource_MoveToForce>();
        Motion->InstanceName = TEXT("ChampionPushKick");
        Motion->Priority = 1100;
        Motion->AccumulateMode = ERootMotionAccumulateMode::Override;
        Motion->Duration = Remaining;
        Motion->StartLocation = Character->GetActorLocation();
        Motion->TargetLocation = PushState.Goal;
        Motion->bRestrictSpeedToExpected = true;
        Motion->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
        Motion->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
        Motion->FinishVelocityParams.SetVelocity = FVector::ZeroVector;
        MotionId = Move->ApplyRootMotionSource(Motion);
    }
    SetComponentTickEnabled(true);
}

void UWHChampionPushComponent::ClearLocalPush()
{
    if (auto* Character = Cast<ACharacter>(GetOwner()))
        if (MotionId) Character->GetCharacterMovement()->RemoveRootMotionSourceByID(MotionId);
    MotionId = 0;
    if (bApplied && SavedAnim.IsValid())
        SavedAnim->SetRootMotionMode(static_cast<ERootMotionMode::Type>(SavedRootMotionMode));
    SavedAnim.Reset();
    bApplied = false;
    SetComponentTickEnabled(false);
}

void UWHChampionPushComponent::StopPush()
{
    ClearLocalPush();
    if (GetOwner()->HasAuthority())
    {
        PushState.bActive = false;
        GetOwner()->ForceNetUpdate();
    }
}

void UWHChampionPushComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
    // 시간이 끝나거나 도중에 사망·회피 무적이 발생하면 남은 이동을 정리
    if (ServerTime() >= PushState.StartedAt + PushState.Duration || !ASC
        || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))
        || FWHCombatStatics::IsInvulnerable(ASC)) StopPush();
}

void UWHChampionPushComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    ClearLocalPush();
    Super::EndPlay(Reason);
}

void UWHChampionPushComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHChampionPushComponent, PushState);
}
