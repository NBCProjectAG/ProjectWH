#include "WHPhaseGimmickComponent.h"

#include "Components/ChildActorComponent.h"
#include "WH/PCG/Environment/Rockfall/WHPhaseRockfallComponent.h"
#include "WH/PCG/RoomTraps/WHRandomFloorTrapController.h"
#include "WH/PCG/RoomTraps/WHRoomTrapBase.h"
#include "WH/PCG/WHRoomComponent.h"

UWHPhaseGimmickComponent::UWHPhaseGimmickComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void UWHPhaseGimmickComponent::BeginPlay()
{
    Super::BeginPlay();
    AActor* Owner = GetOwner();
    if (!Owner || !Owner->HasAuthority()) return;
    RoomComponent = Owner->FindComponentByClass<UWHRoomComponent>();
    PhaseComponent = Owner->FindComponentByClass<UWHRoomPhaseComponent>();
    if (!RoomComponent.IsValid() || !PhaseComponent.IsValid())
    {
        UE_LOG(LogTemp, Error, TEXT("[페이즈 기믹] %s: 방과 페이즈 컴포넌트가 필요합니다."), *GetNameSafe(Owner));
        return;
    }
    RoomComponent->OnRoomStateChanged.AddUObject(this, &ThisClass::HandleRoomStateChanged);
    PhaseComponent->OnPhaseChanged.AddDynamic(this, &ThisClass::HandlePhaseChanged);
    RefreshGimmicks();
}

void UWHPhaseGimmickComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    bEndingPlay = true;
    if (RoomComponent.IsValid()) RoomComponent->OnRoomStateChanged.RemoveAll(this);
    if (PhaseComponent.IsValid()) PhaseComponent->OnPhaseChanged.RemoveDynamic(this, &ThisClass::HandlePhaseChanged);
    StopAll();
    Super::EndPlay(EndPlayReason);
}

void UWHPhaseGimmickComponent::HandlePhaseChanged(EWHRoomPhaseType PreviousPhase, EWHRoomPhaseType NewPhase)
{
    RefreshGimmicks();
}

void UWHPhaseGimmickComponent::HandleRoomStateChanged(UWHRoomComponent* Room)
{
    if (Room == RoomComponent.Get()) RefreshGimmicks();
}

bool UWHPhaseGimmickComponent::IsSupported(UObject* Target)
{
    return IsValid(Target) && (Target->IsA<UWHPhaseRockfallComponent>()
        || Target->IsA<AWHRoomTrapBase>() || Target->IsA<AWHRandomFloorTrapController>());
}

bool UWHPhaseGimmickComponent::SetRunning(UObject* Target, bool bRunning)
{
    if (!IsValid(Target)) return false;
    if (UWHPhaseRockfallComponent* Rockfall = Cast<UWHPhaseRockfallComponent>(Target))
    {
        if (bRunning) return Rockfall->StartGimmick();
        Rockfall->StopGimmick();
        return true;
    }
    if (AWHRoomTrapBase* Trap = Cast<AWHRoomTrapBase>(Target))
    {
        if (bRunning) Trap->StartTrap();
        else Trap->StopTrap();
        return true;
    }
    if (AWHRandomFloorTrapController* Sequence = Cast<AWHRandomFloorTrapController>(Target))
    {
        if (bRunning) Sequence->StartSequence();
        else Sequence->StopSequence();
        return true;
    }
    return false;
}

void UWHPhaseGimmickComponent::StopAll()
{
    const TSet<TWeakObjectPtr<UObject>> Previous = MoveTemp(ActiveTargets);
    ActiveTargets.Reset();
    for (const TWeakObjectPtr<UObject>& Target : Previous) SetRunning(Target.Get(), false);
}

void UWHPhaseGimmickComponent::RefreshGimmicks()
{
    if (bEndingPlay || !GetOwner() || !GetOwner()->HasAuthority()) return;
    if (bApplying)
    {
        bRefreshPending = true;
        return;
    }
    TGuardValue<bool> Guard(bApplying, true);
    do
    {
        bRefreshPending = false;
        if (!RoomComponent.IsValid() || !PhaseComponent.IsValid()
            || RoomComponent->GetRoomState() != EWHRoomStateType::Active
            || PhaseComponent->GetCurrentPhase() == EWHRoomPhaseType::Finished)
        {
            StopAll();
            return;
        }
        const EWHRoomPhaseType Phase = PhaseComponent->GetCurrentPhase();
        TArray<UActorComponent*> Components;
        GetOwner()->GetComponents<UActorComponent>(Components);
        TSet<TWeakObjectPtr<UObject>> Desired;
        for (int32 Index = 0; Index < GimmickRules.Num(); ++Index)
        {
            const FWHPhaseGimmickRuleStruct& Rule = GimmickRules[Index];
            if (!Rule.bEnabled) continue;
            if (Rule.TargetComponentTag.IsNone() || Rule.StartPhase < EWHRoomPhaseType::Phase1
                || Rule.StartPhase > EWHRoomPhaseType::Phase3 || Rule.StopPhase <= Rule.StartPhase)
            {
                if (!ReportedRules.Contains(Index))
                {
                    ReportedRules.Add(Index);
                    UE_LOG(LogTemp, Error, TEXT("[페이즈 기믹] %s: 규칙 %d의 태그 또는 시작/종료 페이즈가 잘못되었습니다."), *GetNameSafe(GetOwner()), Index);
                }
                continue;
            }
            if (Phase < Rule.StartPhase || Phase >= Rule.StopPhase) continue;
            bool bFound = false;
            for (UActorComponent* Component : Components)
            {
                if (!Component->ComponentHasTag(Rule.TargetComponentTag)) continue;
                UChildActorComponent* Child = Cast<UChildActorComponent>(Component);
                UObject* Target = Child ? static_cast<UObject*>(Child->GetChildActor()) : Component;
                if (IsSupported(Target))
                {
                    bFound = true;
                    Desired.Add(Target);
                }
            }
            if (!bFound && !ReportedRules.Contains(Index))
            {
                ReportedRules.Add(Index);
                UE_LOG(LogTemp, Warning, TEXT("[페이즈 기믹] %s: %s 태그에 대응하는 함정, 바닥 제어기, 낙석 관리자가 없습니다."),
                    *GetNameSafe(GetOwner()), *Rule.TargetComponentTag.ToString());
            }
        }
        const TSet<TWeakObjectPtr<UObject>> Previous = ActiveTargets;
        for (const TWeakObjectPtr<UObject>& Target : Previous)
        {
            if (!Desired.Contains(Target))
            {
                ActiveTargets.Remove(Target);
                SetRunning(Target.Get(), false);
            }
        }
        for (const TWeakObjectPtr<UObject>& Target : Desired)
        {
            if (bEndingPlay || bRefreshPending || !RoomComponent.IsValid()
                || RoomComponent->GetRoomState() != EWHRoomStateType::Active) break;
            if (!ActiveTargets.Contains(Target))
            {
                ActiveTargets.Add(Target);
                if (!SetRunning(Target.Get(), true)) ActiveTargets.Remove(Target);
            }
        }
    } while (bRefreshPending && !bEndingPlay);
}
