//WHRoomClearRule_SpawnerTargets.cpp

#include "WHRoomClearRule_SpawnerTargets.h"

#include "WHRoomComponent.h"
#include "WHRoomMonsterSpawnerComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"

void UWHRoomClearRule_SpawnerTargets::BeginRule_Implementation()
{
    EndRule_Implementation();

    UWHRoomComponent* Room = GetRoom();

    if (!Room || !Room->GetOwner() || !GetWorld() || !Room->GetOwner()->HasAuthority() || Room->GetRoomState() != EWHRoomStateType::Active) { return; }

    if (TargetZoneTag.IsNone())
    {
        StopWithError(TEXT("Target Zone Tag is None."));
        return;
    }

    TArray<UWHRoomMonsterSpawnerComponent*> Spawners;
    Room->GetOwner()->GetComponents<UWHRoomMonsterSpawnerComponent>(Spawners);

    bool bFoundTargetSpawner = false;

    for (UWHRoomMonsterSpawnerComponent* Spawner : Spawners)
    {
        if (!IsValid(Spawner) || Spawner->ZoneTag != TargetZoneTag) { continue; }

        bFoundTargetSpawner = true;

        // 이 규칙의 첫 버전은 방 시작 자동 소환,
        // 단일 웨이브만 지원한다.
        if (!Spawner->bSpawnOnRoomStart || Spawner->bStartByTimedCombatRule || Spawner->SpawnerNumber != 0 || Spawner->RepeatInterval > 0.f)
        {
            StopWithError( TEXT("Target spawner must use automatic single-wave spawning."));
            return;
        }

        const auto& Records = Spawner->GetSpawnedMonsterRecords();

        const int32 RequiredMinimum = FMath::Max(1, Spawner->MinSpawnCount);

        if (Records.Num() < RequiredMinimum)
        {
            StopWithError(TEXT("Target spawner did not produce enough monsters."));
            return;
        }

        for (const auto& Monster : Records)
        {
            if (!Monster.IsValid())
            {
                StopWithError(TEXT("A target disappeared before tracking started."));
                return;
            }

            PendingTargets.AddUnique(Monster);
        }
    }

    if (!bFoundTargetSpawner || PendingTargets.IsEmpty())
    {
        StopWithError(TEXT("No target spawner or target monsters were found."));
        return;
    }

    GetWorld()->GetTimerManager().SetTimer(CheckTimerHandle,this, &UWHRoomClearRule_SpawnerTargets::CheckTargets, 0.25f, true);

    CheckTargets();
}

void UWHRoomClearRule_SpawnerTargets::CheckTargets()
{
    UWHRoomComponent* Room = GetRoom();

    if (!Room || !Room->GetOwner() || !Room->GetOwner()->HasAuthority() || Room->GetRoomState() != EWHRoomStateType::Active) { return; }

    for (int32 Index = PendingTargets.Num() - 1;
         Index >= 0;
         --Index)
    {
        AWHMonsterCharacterBase* Monster = PendingTargets[Index].Get();

        // 삭제됐다는 이유만으로 처치했다고 간주하지 않는다.
        if (!IsValid(Monster))
        {
            StopWithError( TEXT("A target disappeared without an observed death."));
            return;
        }

        if (Monster->IsDead())
        {
            PendingTargets.RemoveAtSwap(Index);
        }
    }

    if (PendingTargets.IsEmpty())
    {
        // 성공 처리하고 바닥의 남은 몬스터를 보상 없이 정리한다.
        Room->CompleteRoom( EWHRoomCompletionResultType::Success);
    }
}

void UWHRoomClearRule_SpawnerTargets::EndRule_Implementation()
{
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(CheckTimerHandle);
    }

    PendingTargets.Reset();
}

void UWHRoomClearRule_SpawnerTargets::StopWithError( const TCHAR* Reason)
{
    UWHRoomComponent* Room = GetRoom();

    UE_LOG(LogTemp, Error, TEXT("[WHRoomTargets] %s / Tag=%s: %s"), *GetNameSafe(Room ? Room->GetOwner() : nullptr), *TargetZoneTag.ToString(), Reason);

    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(CheckTimerHandle);
    }

    // 오류를 성공으로 처리하지 않는다.
}