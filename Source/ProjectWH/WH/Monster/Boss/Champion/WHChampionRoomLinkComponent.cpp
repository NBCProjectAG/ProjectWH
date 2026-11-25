#include "WHChampionRoomLinkComponent.h"
#include "WH/Monster/Boss/Shared/WHChampionArena.h"
#include "WHChampionCombatComponent.h"
#include "Components/ChildActorComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "WH/PCG/WHRoomComponent.h"
#include "WH/PCG/Phases/WHRoomPhaseComponent.h"
#include "WH/PCG/Environment/Rockfall/WHRockfallComponent.h"

UWHChampionRoomLinkComponent::UWHChampionRoomLinkComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void UWHChampionRoomLinkComponent::BeginPlay()
{
    Super::BeginPlay();
    if (!GetOwner()->HasAuthority()) return;
    Room = GetOwner()->FindComponentByClass<UWHRoomComponent>();
    Phase = GetOwner()->FindComponentByClass<UWHRoomPhaseComponent>();
    Rockfall = GetOwner()->FindComponentByClass<UWHRockfallComponent>();
    if (!Room.IsValid() || !Phase.IsValid())
    {
        UE_LOG(LogTemp, Error, TEXT("[챔피언 방 연결] %s: WHRoom과 RoomPhase가 필요합니다."), *GetNameSafe(GetOwner()));
        return;
    }
    if (!Phase->UsesSignalTransitions())
        UE_LOG(LogTemp, Warning, TEXT("[챔피언 방 연결] %s: RoomPhase를 Boss Signal로 설정해야 대포효와 낙석 시점이 일치합니다."), *GetNameSafe(GetOwner()));
    Room->OnRoomMonsterRegistered.AddUObject(this, &ThisClass::HandleMonsterRegistered);
    Room->OnRoomStateChanged.AddUObject(this, &ThisClass::HandleRoomStateChanged);
    // 자손 액터나 보스 컴포넌트가 늦게 준비되는 경우에도 이 방의 등록 목록만 재확인한다.
    GetWorld()->GetTimerManager().SetTimer(RetryTimer, this, &ThisClass::RefreshLink, .2f, true);
    RefreshLink();
}

AWHChampionArena* UWHChampionRoomLinkComponent::ResolveArena() const
{
    if (IsValid(ArenaOverride)) return ArenaOverride;
    TArray<UChildActorComponent*> Children;
    GetOwner()->GetComponents(Children);
    for (auto* Child : Children)
        if (Child->GetFName() == ArenaComponentName)
            return Cast<AWHChampionArena>(Child->GetChildActor());
    return nullptr;
}

void UWHChampionRoomLinkComponent::HandleMonsterRegistered(AActor* Monster)
{
    RefreshLink();
}

void UWHChampionRoomLinkComponent::HandleRoomStateChanged(UWHRoomComponent* ChangedRoom)
{
    if (ChangedRoom == Room.Get()) RefreshLink();
}

void UWHChampionRoomLinkComponent::RefreshLink()
{
    if (bStopped || !GetOwner()->HasAuthority() || !Room.IsValid() || !Phase.IsValid()) return;
    if (Room->GetRoomState() == EWHRoomStateType::Cleared)
    {
        StopLink();
        return;
    }
    UWHChampionCombatComponent* Candidate = nullptr;
    for (AActor* Actor : Room->GetLivingRoomMonsters())
    {
        auto* Settings = Actor->FindComponentByClass<UWHChampionCombatComponent>();
        if (!Settings) continue;
        if (Candidate && Candidate != Settings)
        {
            // 여러 보스를 임의로 골라 다른 보스의 포효에 반응하지 않도록 연결을 보류한다.
            if (!bWarnedMultiple)
                UE_LOG(LogTemp, Error, TEXT("[챔피언 방 연결] %s: 챔피언이 둘 이상 등록됐습니다. 중복 생성을 확인하세요."), *GetNameSafe(GetOwner()));
            bWarnedMultiple = true;
            DisconnectChampion();
            return;
        }
        Candidate = Settings;
    }
    if (Champion.Get() != Candidate) DisconnectChampion();
    if (!Candidate) return;
    AWHChampionArena* Arena = ResolveArena();
    if (!Arena)
    {
        if (!bWarnedArena)
            UE_LOG(LogTemp, Warning, TEXT("[챔피언 방 연결] %s: %s 자손 컴포넌트의 Arena를 찾지 못했습니다."), *GetNameSafe(GetOwner()), *ArenaComponentName.ToString());
        bWarnedArena = true;
        return;
    }
    if (!Champion.IsValid())
    {
        Champion = Candidate;
        PreviousArena = Candidate->CombatArena.Get();
        Candidate->OnPhaseTwoRoarStarted.AddUniqueDynamic(this, &ThisClass::HandleRoarStarted);
        // 이미 2페이즈인 보스에 연결된 경우도 방 상태를 맞춘다.
        bPhaseTwoRequested = Candidate->bPhaseTwo;
        UE_LOG(LogTemp, Log, TEXT("[챔피언 방 연결] %s: %s 연결 완료."), *GetNameSafe(GetOwner()), *GetNameSafe(Candidate->GetOwner()));
    }
    AssignedArena = Arena;
    Candidate->CombatArena = Arena;
    // 시작 알림 순서상 방이 아직 Phase1이 아니면 다음 확인까지 요청을 보관한다.
    if (bPhaseTwoRequested && Phase->UsesSignalTransitions()
        && Phase->GetCurrentPhase() == EWHRoomPhaseType::Phase1)
    {
        if (Phase->RequestPhase(EWHRoomPhaseType::Phase2)) bPhaseTwoRequested = false;
    }
    RefreshRockfall();
}

void UWHChampionRoomLinkComponent::RefreshRockfall()
{
    const bool bShouldRun = bUseDestructibleRockfall && !bStopped && Room.IsValid() && Phase.IsValid()
        && Room->GetRoomState() == EWHRoomStateType::Active
        && (Phase->GetCurrentPhase() == EWHRoomPhaseType::Phase2 || Phase->GetCurrentPhase() == EWHRoomPhaseType::Phase3);
    if (!bShouldRun) { StopRockfall(); return; }
    if (bRockfallRunning || !Rockfall.IsValid()) return;
    bRockfallRunning = true;
    SpawnRockfallWave();
    if (bRockfallRunning)
        GetWorld()->GetTimerManager().SetTimer(RockfallTimer, this, &ThisClass::SpawnRockfallWave,
            FMath::Max(.1f, DestructibleRockfallInterval), true);
}

void UWHChampionRoomLinkComponent::SpawnRockfallWave()
{
    if (bStopped || !bRockfallRunning || !Room.IsValid() || !Phase.IsValid() || !Rockfall.IsValid()
        || Room->GetRoomState() != EWHRoomStateType::Active
        || (Phase->GetCurrentPhase() != EWHRoomPhaseType::Phase2 && Phase->GetCurrentPhase() != EWHRoomPhaseType::Phase3))
    {
        StopRockfall();
        return;
    }
    // 회차마다 다른 이름을 써서 낙석 생성기의 중복 실행 방지에 막히지 않게 한다.
    const int32 Spawned = Rockfall->TriggerRockfall(FName(*FString::Printf(TEXT("ChampionPhase_%d"), ++RockfallWaveNumber)));
    UE_LOG(LogTemp, Log, TEXT("[챔피언 낙석] %s: %d회차 %d개 생성"), *GetNameSafe(GetOwner()), RockfallWaveNumber, Spawned);
}

void UWHChampionRoomLinkComponent::StopRockfall()
{
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(RockfallTimer);
    if (bRockfallRunning && Rockfall.IsValid()) Rockfall->StopRockfall();
    bRockfallRunning = false;
}

void UWHChampionRoomLinkComponent::HandleRoarStarted()
{
    if (bStopped || !GetOwner()->HasAuthority() || !Champion.IsValid()) return;
    bPhaseTwoRequested = true;
    RefreshLink();
}

void UWHChampionRoomLinkComponent::DisconnectChampion()
{
    if (Champion.IsValid())
    {
        Champion->OnPhaseTwoRoarStarted.RemoveDynamic(this, &ThisClass::HandleRoarStarted);
        // 외부에서 다른 구역으로 바꿨다면 그 값을 덮어쓰지 않는다.
        if (Champion->CombatArena.Get() == AssignedArena.Get()) Champion->CombatArena = PreviousArena.Get();
    }
    Champion.Reset();
    AssignedArena.Reset();
    PreviousArena.Reset();
    bPhaseTwoRequested = false;
}

void UWHChampionRoomLinkComponent::StopLink()
{
    bStopped = true;
    StopRockfall();
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(RetryTimer);
    if (Room.IsValid())
    {
        Room->OnRoomMonsterRegistered.RemoveAll(this);
        Room->OnRoomStateChanged.RemoveAll(this);
    }
    DisconnectChampion();
}

void UWHChampionRoomLinkComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    StopLink();
    Super::EndPlay(EndPlayReason);
}
