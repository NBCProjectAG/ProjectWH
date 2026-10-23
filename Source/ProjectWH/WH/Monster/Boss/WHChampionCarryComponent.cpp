#include "WHChampionCarryComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "WH/Combat/WHCombatStatics.h"

namespace
{
    FGameplayTag HitReactTag() { return FGameplayTag::RequestGameplayTag(TEXT("State.HitReact")); }
    bool IsDead(UAbilitySystemComponent* ASC)
    {
        return ASC && ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")));
    }
    FGameplayTagContainer CarryBlockedTags()
    {
        FGameplayTagContainer Tags;
        for (const TCHAR* Name : {TEXT("Ability.Attack.Basic"), TEXT("Ability.Skill1"), TEXT("Ability.Skill2"),
            TEXT("Ability.Movement.Dash"), TEXT("Ability.Movement.Dodge"), TEXT("Ability.HitReact")})
            Tags.AddTag(FGameplayTag::RequestGameplayTag(Name));
        return Tags;
    }
}

UWHChampionCarryComponent::UWHChampionCarryComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UWHChampionCarryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHChampionCarryComponent, CarryState);
}

bool UWHChampionCarryComponent::BeginCarry(ACharacter* Victim)
{
    auto* Boss = Cast<ACharacter>(GetOwner());
    auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Victim);
    if (!Boss || !Boss->HasAuthority() || CarryState.Victim || !IsValid(Victim) || Victim == Boss
        || !Victim->IsPlayerControlled() || !ASC || IsDead(ASC) || FWHCombatStatics::IsInvulnerable(ASC)) return false;
    // 여러 보스가 같은 플레이어의 이동 상태를 덮어쓰지 않음
    for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
        if (auto* Other = It->FindComponentByClass<UWHChampionCarryComponent>();
            Other && Other != this && Other->GetCarriedCharacter() == Victim) return false;

    auto* Move = Victim->GetCharacterMovement();
    if (!Move || Move->MovementMode == MOVE_None) return false;
    CarryState.Victim = Victim;
    CarryState.MovementMode = Move->MovementMode;
    CarryState.CustomMode = Move->CustomMovementMode;
    CarryDistance = Boss->GetCapsuleComponent()->GetScaledCapsuleRadius()
        + Victim->GetCapsuleComponent()->GetScaledCapsuleRadius() + 20.f;
    // 두 캡슐의 바닥 높이를 맞춤. 키가 다른 캐릭터도 지면 속으로 끌고 가지 않음
    CarryHeightOffset = Victim->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
        - Boss->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    AddTickPrerequisiteComponent(Boss->GetCharacterMovement());
    OnRep_CarryState();
    Boss->ForceNetUpdate();
    Victim->ForceNetUpdate();
    UE_LOG(LogTemp, Log, TEXT("[ChampionCarry] Begin %s"), *GetNameSafe(Victim));
    return true;
}

void UWHChampionCarryComponent::ApplyLocalRestriction()
{
    auto* Victim = CarryState.Victim.Get();
    if (!Victim || RestrictedVictim == Victim) return;
    RestrictedVictim = Victim;
    // 이동 무시 목록은 자동 복제되지 않으므로 클라이언트에도 같은 예외 적용
    // 보스의 루트 모션 예측이 잡고 있는 플레이어의 캡슐에 걸리지 않게 함
    if (auto* Boss = Cast<ACharacter>(GetOwner()))
    {
        bBossIgnoredVictim = Boss->GetCapsuleComponent()->GetMoveIgnoreActors().Contains(Victim);
        bVictimIgnoredBoss = Victim->GetCapsuleComponent()->GetMoveIgnoreActors().Contains(Boss);
        Boss->GetCapsuleComponent()->IgnoreActorWhenMoving(Victim, true);
        Victim->GetCapsuleComponent()->IgnoreActorWhenMoving(Boss, true);
    }
    SavedMovementMode = CarryState.MovementMode;
    SavedCustomMode = CarryState.CustomMode;
    bSavedControllerYaw = Victim->bUseControllerRotationYaw;
    Victim->bUseControllerRotationYaw = false;
    if (auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Victim))
    {
        RestrictedASC = ASC;
        const auto Tags = CarryBlockedTags();
        // 새 능력을 막고, 실행 중인 공격·조준·회피·피격 모션을 정리
        // 포션이나 UI처럼 GAS 밖의 입력은 이 처리에서 변경하지 않음
        ASC->BlockAbilitiesWithTags(Tags);
        if (GetOwner()->HasAuthority())
        {
            ASC->CancelAbilities(&Tags);
            ASC->AddLooseGameplayTag(HitReactTag(), 1, EGameplayTagReplicationState::TagAndCountToAll);
            bAddedHitReact = true;
        }
    }
    Victim->StopJumping();
    Victim->ConsumeMovementInputVector();
    Victim->GetCharacterMovement()->StopMovementImmediately();
    Victim->GetCharacterMovement()->DisableMovement();
}

void UWHChampionCarryComponent::RemoveLocalRestriction()
{
    auto* Victim = RestrictedVictim.Get();
    auto* ASC = RestrictedASC.Get();
    if (ASC)
    {
        ASC->UnBlockAbilitiesWithTags(CarryBlockedTags());
        // 다른 피격 효과가 가진 태그까지 지우지 않도록 우리가 더한 한 개만 제거
        if (bAddedHitReact)
            ASC->RemoveLooseGameplayTag(HitReactTag(), 1, EGameplayTagReplicationState::TagAndCountToAll);
    }
    bAddedHitReact = false;
    if (Victim)
    {
        if (auto* Boss = Cast<ACharacter>(GetOwner()))
        {
            Boss->GetCapsuleComponent()->IgnoreActorWhenMoving(Victim, bBossIgnoredVictim);
            Victim->GetCapsuleComponent()->IgnoreActorWhenMoving(Boss, bVictimIgnoredBoss);
        }
        Victim->bUseControllerRotationYaw = bSavedControllerYaw;
        Victim->StopJumping();
        Victim->ConsumeMovementInputVector();
        auto* Move = Victim->GetCharacterMovement();
        // 붙잡힌 동안 사망한 플레이어의 이동을 다시 켜지 않음
        if (Move && Move->MovementMode == MOVE_None && !IsDead(ASC))
        {
            Move->StopMovementImmediately();
            Move->SetMovementMode(static_cast<EMovementMode>(SavedMovementMode), SavedCustomMode);
        }
        Victim->ForceNetUpdate();
    }
    RestrictedVictim.Reset();
    RestrictedASC.Reset();
}

void UWHChampionCarryComponent::OnRep_CarryState()
{
    if (RestrictedVictim.Get() != CarryState.Victim.Get()) RemoveLocalRestriction();
    ApplyLocalRestriction();
    SetComponentTickEnabled(CarryState.Victim != nullptr);
}

bool UWHChampionCarryComponent::MoveVictim(FHitResult& Hit)
{
    auto* Victim = CarryState.Victim.Get();
    if (!Victim || IsDead(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Victim))) return false;
    const FVector Destination = GetOwner()->GetActorLocation()
        + GetOwner()->GetActorForwardVector() * CarryDistance + FVector(0, 0, CarryHeightOffset);
    // 플레이어도 실제 캡슐로 이동 경로를 검사. 벽을 넘어 위치만 옮기지 않음
    Victim->SetActorLocation(Destination, true, &Hit, ETeleportType::TeleportPhysics);
    return !Hit.bBlockingHit;
}

void UWHChampionCarryComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (auto* Victim = CarryState.Victim.Get())
    {
        // 로컬 예측에 점프 입력이 남아 있어도 동반 이동에 섞이지 않도록 정리
        Victim->StopJumping();
        Victim->ConsumeMovementInputVector();
        FHitResult Hit;
        if (GetOwner()->HasAuthority() && !MoveVictim(Hit))
        {
            // 능력에서 충돌 피해를 먼저 처리한 뒤 해제. 구독자가 없어도 제한은 반드시 복구
            OnCarryBlocked.Broadcast(Hit);
            ReleaseCarry();
        }
    }
    else if (GetOwner()->HasAuthority())
    {
        ReleaseCarry();
        OnCarryBlocked.Broadcast(FHitResult());
    }
}

void UWHChampionCarryComponent::ReleaseCarry()
{
    if (!GetOwner()->HasAuthority()) return;
    if (auto* Victim = RestrictedVictim.Get())
        UE_LOG(LogTemp, Log, TEXT("[ChampionCarry] Release %s"), *GetNameSafe(Victim));
    CarryState.Victim = nullptr;
    OnRep_CarryState();
    GetOwner()->ForceNetUpdate();
}

void UWHChampionCarryComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (GetOwner()->HasAuthority()) ReleaseCarry();
    else RemoveLocalRestriction();
    Super::EndPlay(Reason);
}
