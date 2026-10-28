//WHRoomPhaseComponent.cpp

#include "WHRoomPhaseComponent.h"
#include "WHPhaseParticipantComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/PCG/WHRoomComponent.h"

namespace
{
    constexpr float PhaseCheckInterval = 0.1f;
    constexpr double BossBindWarningSeconds = 3.0;
}

UWHRoomPhaseComponent::UWHRoomPhaseComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
    SetIsReplicatedByDefault(true);
}

void UWHRoomPhaseComponent::GetLifetimeReplicatedProps(
    TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);

    DOREPLIFETIME(
        UWHRoomPhaseComponent,
        CurrentPhase);
}

void UWHRoomPhaseComponent::BeginPlay()
{
    Super::BeginPlay();

    AActor* Owner = GetOwner();

    if (!Owner || !Owner->HasAuthority())
    {
        return;
    }

    UWHRoomComponent* Room =
        Owner->FindComponentByClass<UWHRoomComponent>();

    RoomComponent = Room;

    if (Room)
    {
        Room->OnRoomStateChanged.AddUObject(
            this,
            &ThisClass::HandleRoomStateChanged);

        // 이미 시작된 방에 붙은 경우 현재 상태도 확인한다.
        HandleRoomStateChanged(Room);
    }
    else if (bStartWithRoom)
    {
        UE_LOG(
            LogTemp,
            Error,
            TEXT("[방 페이즈] %s에 WHRoomComponent가 없습니다."),
            *GetNameSafe(Owner));
    }
}

void UWHRoomPhaseComponent::EndPlay(
    const EEndPlayReason::Type EndPlayReason)
{
    bEndingPlay = true;
    bHasPendingPhase = false;

    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(
            TransitionTimerHandle);
    }

    if (UWHRoomComponent* Room = RoomComponent.Get())
    {
        Room->OnRoomStateChanged.RemoveAll(this);
    }

    OnPhaseChanged.Clear();

    Super::EndPlay(EndPlayReason);
}

void UWHRoomPhaseComponent::HandleRoomStateChanged(
    UWHRoomComponent* Room)
{
    if (!Room || Room != RoomComponent.Get())
    {
        return;
    }

    if (Room->GetRoomState() == EWHRoomStateType::Active)
    {
        if (bStartWithRoom)
        {
            StartPhases();
        }
    }
    else if (
        Room->GetRoomState() == EWHRoomStateType::Cleared)
    {
        FinishPhases();
    }
}

bool UWHRoomPhaseComponent::StartPhases()
{
    AActor* Owner = GetOwner();

    if (!Owner
        || !Owner->HasAuthority()
        || !GetWorld()
        || bEndingPlay
        || CurrentPhase != EWHRoomPhaseType::Waiting)
    {
        return false;
    }

    if (const UWHRoomComponent* Room = RoomComponent.Get())
    {
        if (Room->GetRoomState() != EWHRoomStateType::Active)
        {
            return false;
        }
    }

    if (TriggerMode == EWHRoomPhaseTriggerType::BossHealth
        && !(Phase2HealthRatio > 0.f && Phase2HealthRatio < 1.f
            && (!bEnablePhase3 || (Phase3HealthRatio > 0.f && Phase3HealthRatio < Phase2HealthRatio))))
    {
        UE_LOG(
            LogTemp,
            Error,
            TEXT("[방 페이즈] %s: 체력 비율은 0 < 3페이즈 < 2페이즈 < 1이어야 합니다."),
            *GetNameSafe(Owner));

        return false;
    }

    bBossBindWarningLogged = false;

    // 자동 전환 방식에만 서버 타이머를 사용한다.
    if (TriggerMode != EWHRoomPhaseTriggerType::BossSignal)
    {
        GetWorld()->GetTimerManager().SetTimer(
            TransitionTimerHandle,
            this,
            &ThisClass::CheckAutomaticTransition,
            PhaseCheckInterval,
            true);
    }

    ChangePhase(EWHRoomPhaseType::Phase1);
    return true;
}

bool UWHRoomPhaseComponent::RequestPhase(
    EWHRoomPhaseType NewPhase)
{
    AActor* Owner = GetOwner();

    if (!Owner
        || !Owner->HasAuthority()
        || bEndingPlay
        || TriggerMode != EWHRoomPhaseTriggerType::BossSignal)
    {
        return false;
    }

    // 종료가 예약되었다면 추가 진행 요청을 받지 않는다.
    if (bHasPendingPhase
        && PendingPhase == EWHRoomPhaseType::Finished)
    {
        return false;
    }

    const bool bAllowed =
        (CurrentPhase == EWHRoomPhaseType::Phase1
            && NewPhase == EWHRoomPhaseType::Phase2)
        || (bEnablePhase3 && CurrentPhase == EWHRoomPhaseType::Phase2
            && NewPhase == EWHRoomPhaseType::Phase3);

    if (!bAllowed)
    {
        return false;
    }

    ChangePhase(NewPhase);
    return true;
}

bool UWHRoomPhaseComponent::BindBoss(AActor* InBoss)
{
    return BindHealthTarget(InBoss);
}

bool UWHRoomPhaseComponent::BindHealthTarget(AActor* InTarget)
{
    AActor* Owner = GetOwner();

    if (!Owner
        || !Owner->HasAuthority()
        || bEndingPlay
        || CurrentPhase == EWHRoomPhaseType::Finished
        || !IsValid(InTarget))
    {
        return false;
    }

    UAbilitySystemComponent* ASC =
        UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(
            InTarget);

    if (!ASC
        || !ASC->HasAttributeSetForAttribute(
            UWHCharacterAttributeSet::GetHealthAttribute())
        || !ASC->HasAttributeSetForAttribute(
            UWHCharacterAttributeSet::GetMaxHealthAttribute()))
    {
        return false;
    }

    const float Health = ASC->GetNumericAttribute(
        UWHCharacterAttributeSet::GetHealthAttribute());

    const float MaxHealth = ASC->GetNumericAttribute(
        UWHCharacterAttributeSet::GetMaxHealthAttribute());

    if (!FMath::IsFinite(Health) || !FMath::IsFinite(MaxHealth)
        || Health <= 0.f || MaxHealth <= 0.f)
    {
        return false;
    }

    if (!UWHPhaseParticipantComponent::BindActorToPhase(InTarget, this))
    {
        return false;
    }

    HealthTarget = InTarget;
    bBossBound = true;
    bBossBindWarningLogged = false;

    return true;
}

void UWHRoomPhaseComponent::CheckAutomaticTransition()
{
    AActor* Owner = GetOwner();

    if (!Owner
        || !Owner->HasAuthority()
        || bEndingPlay)
    {
        return;
    }

    if (CurrentPhase == EWHRoomPhaseType::Waiting
        || CurrentPhase == EWHRoomPhaseType::Finished)
    {
        return;
    }

    if (TriggerMode == EWHRoomPhaseTriggerType::ElapsedTime)
    {
        const double Elapsed =
            GetWorld()->GetTimeSeconds() - PhaseStartedAt;

        if (CurrentPhase == EWHRoomPhaseType::Phase1
            && Elapsed >= FMath::Max(0.1f, Phase1Duration))
        {
            ChangePhase(EWHRoomPhaseType::Phase2);
        }
        else if (
            bEnablePhase3 && CurrentPhase == EWHRoomPhaseType::Phase2
            && Elapsed >= FMath::Max(0.1f, Phase2Duration))
        {
            ChangePhase(EWHRoomPhaseType::Phase3);
        }

        return;
    }

    if (TriggerMode != EWHRoomPhaseTriggerType::BossHealth)
    {
        return;
    }

    if (!bBossBound)
    {
        if (!bBossBindWarningLogged
            && GetWorld()->GetTimeSeconds() - PhaseStartedAt
                >= BossBindWarningSeconds)
        {
            bBossBindWarningLogged = true;

            UE_LOG(
                LogTemp,
                Warning,
                TEXT("[방 페이즈] %s: 체력 기준 대상이 연결되지 않았습니다. 초기화된 액터로 BindHealthTarget을 호출하거나 WH Phase Health Target 컴포넌트를 설정해야 합니다."),
                *GetNameSafe(Owner));
        }

        return;
    }

    AActor* Target = HealthTarget.Get();

    if (!IsValid(Target))
    {
        FinishPhases();
        return;
    }

    UAbilitySystemComponent* ASC =
        UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(
            Target);

    if (!ASC
        || !ASC->HasAttributeSetForAttribute(
            UWHCharacterAttributeSet::GetHealthAttribute())
        || !ASC->HasAttributeSetForAttribute(
            UWHCharacterAttributeSet::GetMaxHealthAttribute()))
    {
        FinishPhases();
        return;
    }

    const float Health = ASC->GetNumericAttribute(
        UWHCharacterAttributeSet::GetHealthAttribute());

    const float MaxHealth = ASC->GetNumericAttribute(
        UWHCharacterAttributeSet::GetMaxHealthAttribute());

    if (!FMath::IsFinite(Health) || !FMath::IsFinite(MaxHealth))
    {
        return;
    }

    if (Health <= 0.f)
    {
        FinishPhases();
        return;
    }

    if (MaxHealth <= 0.f)
    {
        return;
    }

    const float Ratio = Health / MaxHealth;

    // 큰 피해로 두 기준을 함께 넘으면,
    // Phase2에 진입한 다음 검사에서 Phase3으로 진행한다.
    if (CurrentPhase == EWHRoomPhaseType::Phase1
        && Ratio <= Phase2HealthRatio)
    {
        ChangePhase(EWHRoomPhaseType::Phase2);
    }
    else if (
        bEnablePhase3 && CurrentPhase == EWHRoomPhaseType::Phase2
        && Ratio <= Phase3HealthRatio)
    {
        ChangePhase(EWHRoomPhaseType::Phase3);
    }
}

void UWHRoomPhaseComponent::FinishPhases()
{
    AActor* Owner = GetOwner();

    if (!Owner
        || !Owner->HasAuthority()
        || bEndingPlay
        || CurrentPhase == EWHRoomPhaseType::Finished)
    {
        return;
    }

    ChangePhase(EWHRoomPhaseType::Finished);
}

void UWHRoomPhaseComponent::ChangePhase(
    EWHRoomPhaseType NewPhase)
{
    AActor* Owner = GetOwner();

    if (!IsValid(Owner)
        || !Owner->HasAuthority()
        || !GetWorld()
        || bEndingPlay
        || CurrentPhase == EWHRoomPhaseType::Finished
        || CurrentPhase == NewPhase)
    {
        return;
    }

    if (bBroadcastingPhase)
    {
        // 현재 알림을 끝낸 뒤 예약된 전환을 처리한다.
        // 종료 요청은 다른 전환 요청보다 우선한다.
        if (!(bHasPendingPhase
            && PendingPhase == EWHRoomPhaseType::Finished))
        {
            PendingPhase = NewPhase;
            bHasPendingPhase = true;
        }

        return;
    }

    while (CurrentPhase != NewPhase)
    {
        const EWHRoomPhaseType PreviousPhase = CurrentPhase;

        CurrentPhase = NewPhase;
        PhaseStartedAt = GetWorld()->GetTimeSeconds();

        // 시간 방식은 마지막 페이즈에 도달하면 검사를 끝낸다.
        // 체력 방식은 기준 대상의 체력 0 확인을 위해 검사를 유지한다.
        if (NewPhase == EWHRoomPhaseType::Finished
            || (TriggerMode ==
                    EWHRoomPhaseTriggerType::ElapsedTime
                && NewPhase == EWHRoomPhaseType::Phase3))
        {
            GetWorld()->GetTimerManager().ClearTimer(
                TransitionTimerHandle);
        }

        GetOwner()->ForceNetUpdate();

        UE_LOG(
            LogTemp,
            Log,
            TEXT("[방 페이즈] %s: %d → %d"),
            *GetNameSafe(GetOwner()),
            static_cast<int32>(PreviousPhase),
            static_cast<int32>(NewPhase));

        {
            TGuardValue<bool> BroadcastGuard(
                bBroadcastingPhase,
                true);

            OnPhaseChanged.Broadcast(
                PreviousPhase,
                NewPhase);
        }

        // 알림을 받은 쪽에서 방을 제거했을 수도 있다.
        if (bEndingPlay
            || !IsValid(GetOwner())
            || GetOwner()->IsActorBeingDestroyed())
        {
            bHasPendingPhase = false;
            break;
        }

        if (CurrentPhase == EWHRoomPhaseType::Finished)
        {
            bHasPendingPhase = false;
            break;
        }

        if (!bHasPendingPhase)
        {
            break;
        }

        NewPhase = PendingPhase;
        bHasPendingPhase = false;
    }
}

void UWHRoomPhaseComponent::OnRep_CurrentPhase(
    EWHRoomPhaseType PreviousPhase)
{
    // 클라이언트는 중간 페이즈를 건너뛰어 받을 수 있다.
    // 표현은 전달받은 현재 페이즈를 기준으로 맞춘다.
    OnPhaseChanged.Broadcast(
        PreviousPhase,
        CurrentPhase);
}
