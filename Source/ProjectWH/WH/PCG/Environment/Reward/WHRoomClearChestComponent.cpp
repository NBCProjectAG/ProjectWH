#include "WHRoomClearChestComponent.h"
#include "WH/PCG/WHRoomComponent.h"
#include "WH/Interaction/WHTreasureChest.h"
#include "Engine/World.h"
#include "TimerManager.h"

UWHRoomClearChestComponent::UWHRoomClearChestComponent()
{
    PrimaryComponentTick.bCanEverTick=false;
}

void UWHRoomClearChestComponent::BeginPlay()
{
    Super::BeginPlay();
    if (!GetOwner() || !GetOwner()->HasAuthority()) return;
    RoomComponent=GetOwner()->FindComponentByClass<UWHRoomComponent>();
    if (UWHRoomComponent* Room=RoomComponent.Get()) Room->OnRoomStateChanged.AddUObject(this,&UWHRoomClearChestComponent::HandleRoomStateChanged);
    else UE_LOG(LogTemp,Warning,TEXT("[WHRoomClearChest] %s has no WHRoomComponent"),*GetNameSafe(GetOwner()));
}

void UWHRoomClearChestComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (UWHRoomComponent* Room=RoomComponent.Get()) Room->OnRoomStateChanged.RemoveAll(this);
    if (UWorld* World=GetWorld()) World->GetTimerManager().ClearTimer(SpawnTimer);
    Super::EndPlay(EndPlayReason);
}

void UWHRoomClearChestComponent::HandleRoomStateChanged(UWHRoomComponent* Room)
{
    if (bSpawned || !Room || Room->GetRoomState()!=EWHRoomStateType::Cleared
        || Room->GetCompletionResult()!=EWHRoomCompletionResultType::Success) return;
    bSpawned=true;
    if (SpawnDelay>0.f) GetWorld()->GetTimerManager().SetTimer(SpawnTimer,this,&UWHRoomClearChestComponent::SpawnChest,SpawnDelay,false);
    else SpawnChest();
}

void UWHRoomClearChestComponent::SpawnChest()
{
    UWHRoomComponent* Room=RoomComponent.Get();
    if (!Room) return;
    TSubclassOf<AWHTreasureChest> Class=ChestClass;
    if (!Class) Class=LoadClass<AWHTreasureChest>(nullptr,TEXT("/Game/WH/Interaction/BP_WHTreasureChest.BP_WHTreasureChest_C"));
    if (!Class) { UE_LOG(LogTemp,Error,TEXT("[WHRoomClearChest] %s: chest class could not be loaded"),*GetNameSafe(GetOwner()));return; }

    // 배치 위치가 바닥에서 조금 떠 있어도 바닥에 내려 놓는다.
    // 맵 지형(WorldStatic 오브젝트)만 바닥으로 본다. 루팅이 남아 사라지지 않은 시체 위에 얹히지 않게 하기 위함.
    UWorld* World=GetWorld();
    FVector Location=GetComponentLocation();
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RoomClearChestComponent),false);
    if (World->LineTraceSingleByObjectType(Hit,Location+FVector(0.f,0.f,100.f),Location-FVector(0.f,0.f,1000.f),FCollisionObjectQueryParams(ECC_WorldStatic),Query))
        Location=Hit.ImpactPoint;

    // 시체 등에 겹쳐도 위로 밀어 올리지 않고 그 자리에 놓는다.
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AWHTreasureChest* Chest=World->SpawnActor<AWHTreasureChest>(Class,Location,FRotator(0.f,GetComponentRotation().Yaw,0.f),Params);
    if (Chest) Room->AddRoomActor(Chest);
    else UE_LOG(LogTemp,Error,TEXT("[WHRoomClearChest] %s failed to spawn chest at %s"),*GetNameSafe(GetOwner()),*Location.ToCompactString());
}
