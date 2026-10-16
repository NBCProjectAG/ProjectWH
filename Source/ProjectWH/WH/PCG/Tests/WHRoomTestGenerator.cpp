//WHRoomTestGenerator.cpp

#include "WHRoomTestGenerator.h"

#include "Rooms/DungeonRoomBase.h"
#include "WH/PCG/WHRoomComponent.h"
#include "WH/PCG/RoomTraps/WHRoomTrapBase.h"
#include "WH/PCG/WHRoomProgression.h"
#include "WH/PCG/WHFloorModeData.h"
#include "WH/PCG/WHDungeonConfigData.h"

AWHRoomTestGenerator::AWHRoomTestGenerator()
{
    Layout.RoomCount = 0;
    Layout.FinalRooms.Reset();
    Layout.PuzzleCount = 0;
    Layout.SecretMerchantCount = 0;
}

void AWHRoomTestGenerator::BeginPlay()
{
    Super::BeginPlay();

    if (!HasAuthority())
    {
        return;
    }

    OnDungeonGenerated.AddDynamic(
        this,
        &AWHRoomTestGenerator::HandleTestRoomGenerated);

    // 레벨 액터의 초기화가 끝난 다음 생성한다.
    GenerationStartHandle =
        GetWorldTimerManager().SetTimerForNextTick(
            this,
            &AWHRoomTestGenerator::GenerateTestRoom);
}

void AWHRoomTestGenerator::GenerateTestRoom()
{
    if (!HasAuthority())
    {
        return;
    }

    GetWorldTimerManager().ClearTimer(PlayerWaitHandle);
    TestRoom.Reset();

    if (TestProgression)
    {
        TestProgression->Stop();
        TestProgression = nullptr;
    }

    FDungeonLayoutStruct TestLayout = Layout;

    // 무작위 중간 방은 생성하지 않는다.
    TestLayout.RoomCount = 0;
    TestLayout.PuzzleCount = 0;
    TestLayout.SecretMerchantCount = 0;

    if (!bEnableRoomConnections)
    {
        TestLayout.FinalRooms.Reset();
        TestLayout.ConnectorClass = nullptr;
    }

    GenerateWithLayout(TestLayout, Seed);
}

void AWHRoomTestGenerator::HandleTestRoomGenerated(bool bSuccess)
{
    if (!HasAuthority())
    {
        return;
    }

    GetWorldTimerManager().ClearTimer(PlayerWaitHandle);
    TestRoom.Reset();

    if (TestProgression)
    {
        TestProgression->Stop();
        TestProgression = nullptr;
    }

    if (!bSuccess)
    {
        UE_LOG(LogTemp, Error,
            TEXT("테스트 방 생성에 실패했습니다."));
        return;
    }

    ADungeonRoomBase* RoomActor = GetStartRoom();

    UWHRoomComponent* Room = IsValid(RoomActor)
        ? RoomActor->FindComponentByClass<UWHRoomComponent>()
        : nullptr;

    if (!Room)
    {
        UE_LOG(LogTemp, Error,
            TEXT("테스트 시작 방에 WHRoomComponent가 없습니다."));
        return;
    }

    if (bEnableRoomConnections)
    {
        TestFloorMode = NewObject<UWHFloorModeData>(this);
        TestFloorMode->Progression =
            EWHRoomProgressionType::LockedRooms;

        TestFloorMode->bRequireAllRoomsClearedForBonfire = false;

        TestDungeonConfig = NewObject<UWHDungeonConfigData>(this);
        TestDungeonConfig->RoomAdvanceCountdownSeconds = 3.f;
        TestDungeonConfig->RoomTransitionFadeSeconds = 0.3f;

        TestProgression = NewObject<UWHRoomProgression>(this);

        // 생성된 모든 방의 초기화와 함정 연결도 이 함수가 처리한다.
        TestProgression->Start(
            this,
            TestFloorMode.Get(),
            TestDungeonConfig.Get());
    }
    else
    {
        // 기존 방 하나 테스트 방식.
        Room->InitRoom(
            true,
            GetRoomContent(
                RoomActor,
                EDungeonContentCategoryType::Monster));

        for (AActor* Actor : GetRoomContent(
                RoomActor,
                EDungeonContentCategoryType::Trap))
        {
            if (AWHRoomTrapBase* Trap = Cast<AWHRoomTrapBase>(Actor))
            {
                Trap->BindToRoom(Room);
            }
        }
    }

    TestRoom = Room;

    GetWorldTimerManager().SetTimer(
        PlayerWaitHandle,
        this,
        &AWHRoomTestGenerator::TryStartTestRoom,
        0.1f,
        true);
}

void AWHRoomTestGenerator::TryStartTestRoom()
{
    UWHRoomComponent* Room = TestRoom.Get();

    if (!Room
        || Room->GetRoomState() != EWHRoomStateType::Unvisited)
    {
        GetWorldTimerManager().ClearTimer(PlayerWaitHandle);
        return;
    }

    if (Room->GetPlayersInRoom().IsEmpty())
    {
        return;
    }

    GetWorldTimerManager().ClearTimer(PlayerWaitHandle);
    Room->StartRoom();
}

void AWHRoomTestGenerator::EndPlay(
    const EEndPlayReason::Type EndPlayReason)
{
    if (TestProgression)
    {
        TestProgression->Stop();
        TestProgression = nullptr;
    }
    
    GetWorldTimerManager().ClearTimer(GenerationStartHandle);
    GetWorldTimerManager().ClearTimer(PlayerWaitHandle);

    OnDungeonGenerated.RemoveDynamic(
        this,
        &AWHRoomTestGenerator::HandleTestRoomGenerated);

    TestRoom.Reset();

    Super::EndPlay(EndPlayReason);
}

