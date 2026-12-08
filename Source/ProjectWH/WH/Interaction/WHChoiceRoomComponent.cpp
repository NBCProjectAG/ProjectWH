#include "WHChoiceRoomComponent.h"

#include "WHTreasureChest.h"
#include "Components/ChildActorComponent.h"
#include "Components/SceneComponent.h"
#include "Connectors/DungeonPortal.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Generation/DungeonGenerator.h"
#include "Rooms/DungeonRoomBase.h"
#include "UObject/ConstructorHelpers.h"
#include "WH/PCG/WHRoomComponent.h"
#include "WH/PCG/WHRoomMonsterSpawnerComponent.h"
#include "WH/PCG/WHRoomSpotMonsterSpawnerComponent.h"

UWHChoiceRoomComponent::UWHChoiceRoomComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	ClearButtonClass = AWHChoiceRoomButton::StaticClass();
	static ConstructorHelpers::FClassFinder<AWHTreasureChest> Chest(TEXT("/Game/WH/Interaction/BP_WHTreasureChest"));
	if (Chest.Succeeded())
	{
		TreasureChestClass = Chest.Class;
	}
}

UActorComponent* UWHChoiceRoomComponent::ResolveNamedComponent(FName ComponentName) const
{
	if (!GetOwner() || ComponentName.IsNone())
	{
		return nullptr;
	}
	TInlineComponentArray<UActorComponent*> Components(GetOwner());
	for (UActorComponent* Component : Components)
	{
		if (IsValid(Component) && Component->GetFName() == ComponentName)
		{
			return Component;
		}
	}
	return nullptr;
}

USceneComponent* UWHChoiceRoomComponent::ResolvePoint(FName ComponentName) const
{
	return Cast<USceneComponent>(ResolveNamedComponent(ComponentName));
}

AWHChoiceRoomDoor* UWHChoiceRoomComponent::ResolveDoor(const FWHChoiceRoomSlotStruct& Slot) const
{
	const UChildActorComponent* Child = Cast<UChildActorComponent>(ResolveNamedComponent(Slot.DoorComponentName));
	return Child ? Cast<AWHChoiceRoomDoor>(Child->GetChildActor()) : nullptr;
}

void UWHChoiceRoomComponent::TrackSpawnedActor(AActor* Actor) const
{
	if (IsValid(Actor))
	{
		if (UWHRoomComponent* RoomComponent = GetOwner()->FindComponentByClass<UWHRoomComponent>())
		{
			RoomComponent->AddRoomActor(Actor);
		}
	}
}

void UWHChoiceRoomComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}
	if (Rooms.Num() != 3)
	{
		UE_LOG(LogTemp, Error, TEXT("[WHChoiceRoom] %s requires exactly three slots"), *GetOwner()->GetName());
		return;
	}
	ParentRoom = GetOwner()->FindComponentByClass<UWHRoomComponent>();
	if (!ParentRoom.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("[WHChoiceRoom] %s requires a WHRoomComponent"), *GetOwner()->GetName());
		return;
	}
	ParentRoom->OnRoomInitialized.AddUObject(this, &UWHChoiceRoomComponent::HandleRoomInitialized);
	HandleRoomInitialized(ParentRoom.Get());

	AssignedTypes = { EWHChoiceRoomType::Clear, EWHChoiceRoomType::Treasure, EWHChoiceRoomType::Monster };
	for (int32 Index = AssignedTypes.Num() - 1; Index > 0; --Index)
	{
		AssignedTypes.Swap(Index, FMath::RandRange(0, Index));
	}
	OpenedRooms.Init(false, Rooms.Num());
	for (int32 Index = 0; Index < Rooms.Num(); ++Index)
	{
		if (AWHChoiceRoomDoor* Door = ResolveDoor(Rooms[Index]))
		{
			Door->BindRoom(this, Index);
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("[WHChoiceRoom] Slot %d needs an AWHChoiceRoomDoor child actor"), Index + 1);
		}
	}
}

void UWHChoiceRoomComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ClearCheckTimer);
	}
	if (UWHRoomComponent* RoomComponent = ParentRoom.Get())
	{
		RoomComponent->OnRoomInitialized.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void UWHChoiceRoomComponent::HandleRoomInitialized(UWHRoomComponent* RoomComponent)
{
	if (RoomComponent == ParentRoom.Get() && !RoomComponent->ConfigureManualClearRule())
	{
		UE_LOG(LogTemp, Error, TEXT("[WHChoiceRoom] %s could not install its manual clear rule"), *GetOwner()->GetName());
	}
}

bool UWHChoiceRoomComponent::StartSpawnerGroup(int32 SpawnerNumber)
{
	if (SpawnerNumber <= 0 || !ParentRoom.IsValid()
		|| ParentRoom->GetRoomState() != EWHRoomStateType::Active)
	{
		return false;
	}
	TArray<UWHRoomMonsterSpawnerComponent*> WaveSpawners;
	GetOwner()->GetComponents<UWHRoomMonsterSpawnerComponent>(WaveSpawners);
	TArray<UWHRoomSpotMonsterSpawnerComponent*> SpotSpawners;
	GetOwner()->GetComponents<UWHRoomSpotMonsterSpawnerComponent>(SpotSpawners);
	bool bCanStart = false;
	for (const UWHRoomMonsterSpawnerComponent* Spawner : WaveSpawners)
	{
		bCanStart |= IsValid(Spawner) && Spawner->GetSpawnerNumber() == SpawnerNumber
			&& Spawner->CanStartSpawning();
	}
	for (const UWHRoomSpotMonsterSpawnerComponent* Spawner : SpotSpawners)
	{
		bCanStart |= IsValid(Spawner) && Spawner->GetSpawnerNumber() == SpawnerNumber
			&& Spawner->CanStartSpawning();
	}
	if (!bCanStart)
	{
		return false;
	}
	for (UWHRoomMonsterSpawnerComponent* Spawner : WaveSpawners)
	{
		if (IsValid(Spawner) && Spawner->GetSpawnerNumber() == SpawnerNumber)
		{
			Spawner->StartSpawning();
		}
	}
	for (UWHRoomSpotMonsterSpawnerComponent* Spawner : SpotSpawners)
	{
		if (IsValid(Spawner) && Spawner->GetSpawnerNumber() == SpawnerNumber)
		{
			Spawner->StartSpawning();
		}
	}
	return true;
}

void UWHChoiceRoomComponent::OpenRoom(int32 SlotIndex)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !OpenedRooms.IsValidIndex(SlotIndex)
		|| OpenedRooms[SlotIndex] || SelectedSlot != INDEX_NONE)
	{
		return;
	}
	const FWHChoiceRoomSlotStruct& Slot = Rooms[SlotIndex];
	AWHChoiceRoomDoor* Door = ResolveDoor(Slot);
	if (!Door)
	{
		return;
	}
	UWHRoomComponent* RoomComponent = ParentRoom.Get();
	if (!RoomComponent || RoomComponent->GetRoomState() != EWHRoomStateType::Active)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHChoiceRoom] %s cannot open a door before its room becomes active"), *GetOwner()->GetName());
		return;
	}
	const EWHChoiceRoomType Type = AssignedTypes[SlotIndex];
	const int32 SpawnerNumber = Type == EWHChoiceRoomType::Monster
		? Slot.MonsterSpawnerNumber : Slot.RegularSpawnerNumber;
	if (!StartSpawnerGroup(SpawnerNumber))
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHChoiceRoom] Slot %d opens without monsters: spawner group %d is not ready"),
			SlotIndex + 1, SpawnerNumber);
	}
	OpenedRooms[SlotIndex] = true;
	SelectedSlot = SlotIndex;
	ActiveSpawnerNumber = SpawnerNumber;
	Door->OpenDoor();
	for (int32 Index = 0; Index < Rooms.Num(); ++Index)
	{
		if (Index != SlotIndex)
		{
			if (AWHChoiceRoomDoor* OtherDoor = ResolveDoor(Rooms[Index]))
			{
				OtherDoor->SetLockedOut(true);
			}
		}
	}

	if (Type == EWHChoiceRoomType::Treasure)
	{
		TSubclassOf<AWHTreasureChest> ChestClass = TreasureChestClass;
		if (!ChestClass)
		{
			ChestClass = LoadClass<AWHTreasureChest>(nullptr,
				TEXT("/Game/WH/Interaction/BP_WHTreasureChest.BP_WHTreasureChest_C"));
		}
		if (!ChestClass)
		{
			UE_LOG(LogTemp, Error, TEXT("[WHChoiceRoom] Slot %d cannot spawn treasure: TreasureChestClass is unset and the default chest BP could not be loaded"), SlotIndex + 1);
		}
		else if (USceneComponent* Point = ResolvePoint(Slot.ChestSpawnPointName))
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AWHTreasureChest* Chest = GetWorld()->SpawnActor<AWHTreasureChest>(ChestClass, Point->GetComponentTransform(), Params);
			if (Chest)
			{
				TrackSpawnedActor(Chest);
			}
			else
			{
				UE_LOG(LogTemp, Error, TEXT("[WHChoiceRoom] Slot %d failed to spawn chest %s at %s"),
					SlotIndex + 1, *GetNameSafe(ChestClass.Get()), *Point->GetComponentLocation().ToString());
			}
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("[WHChoiceRoom] Slot %d cannot spawn treasure: ChestSpawnPointName '%s' was not found"),
				SlotIndex + 1, *Slot.ChestSpawnPointName.ToString());
		}
	}
	else if (Type == EWHChoiceRoomType::Clear && ClearButtonClass)
	{
		if (USceneComponent* Point = ResolvePoint(Slot.ButtonSpawnPointName))
		{
			AWHChoiceRoomButton* Button = GetWorld()->SpawnActor<AWHChoiceRoomButton>(ClearButtonClass, Point->GetComponentTransform());
			if (Button)
			{
				Button->BindRoom(this, SlotIndex);
				ActiveClearButton = Button;
				TrackSpawnedActor(Button);
			}
		}
	}
	GetWorld()->GetTimerManager().SetTimer(ClearCheckTimer, this,
		&UWHChoiceRoomComponent::CheckSelectedRoomClear, 0.5f, true);
}

void UWHChoiceRoomComponent::CheckSelectedRoomClear()
{
	UWHRoomComponent* RoomComponent = ParentRoom.Get();
	if (!RoomComponent || RoomComponent->GetRoomState() != EWHRoomStateType::Active)
	{
		GetWorld()->GetTimerManager().ClearTimer(ClearCheckTimer);
		return;
	}
	if (!RoomComponent->GetLivingRoomMonsters().IsEmpty())
	{
		return;
	}
	TArray<UWHRoomMonsterSpawnerComponent*> Spawners;
	GetOwner()->GetComponents<UWHRoomMonsterSpawnerComponent>(Spawners);
	for (const UWHRoomMonsterSpawnerComponent* Spawner : Spawners)
	{
		if (Spawner && Spawner->GetSpawnerNumber() == ActiveSpawnerNumber
			&& Spawner->HasPendingWaves())
		{
			return;
		}
	}
	GetWorld()->GetTimerManager().ClearTimer(ClearCheckTimer);
	SelectedSlot = INDEX_NONE;
	ActiveSpawnerNumber = 0;
	for (int32 Index = 0; Index < Rooms.Num(); ++Index)
	{
		if (!OpenedRooms[Index])
		{
			if (AWHChoiceRoomDoor* Door = ResolveDoor(Rooms[Index]))
			{
				Door->SetLockedOut(false);
			}
		}
	}
}

bool UWHChoiceRoomComponent::PlaceExistingPortals(const FTransform& PortalTransform)
{
	ADungeonRoomBase* OwnerRoom = Cast<ADungeonRoomBase>(GetOwner());
	if (!OwnerRoom)
	{
		return false;
	}
	for (TActorIterator<ADungeonGenerator> It(GetWorld()); It; ++It)
	{
		ADungeonGenerator* Generator = *It;
		if (!Generator || !Generator->GetRooms().Contains(OwnerRoom))
		{
			continue;
		}
		TArray<ADungeonPortal*> Portals;
		for (const FDungeonConnectionStruct& Connection : Generator->GetConnections())
		{
			if (Connection.FromRoom == OwnerRoom)
			{
				if (ADungeonPortal* Portal = Cast<ADungeonPortal>(Connection.Connector))
				{
					Portals.Add(Portal);
				}
			}
		}
		if (Portals.IsEmpty())
		{
			return false;
		}
		for (int32 Index = 0; Index < Portals.Num(); ++Index)
		{
			ADungeonPortal* Portal = Portals[Index];
			FTransform Transform = PortalTransform;
			const float SideOffset = (Index - (Portals.Num() - 1) * 0.5f) * PortalSpacing;
			Transform.AddToTranslation(PortalTransform.GetRotation().GetRightVector() * SideOffset);
			Portal->SetReplicateMovement(true);
			Portal->SetActorTransform(Transform);
			Portal->ForceNetUpdate();
		}
		return true;
	}
	return false;
}

int32 UWHChoiceRoomComponent::GetOpenedRoomCount() const
{
	int32 Count = 0;
	for (const bool bOpened : OpenedRooms)
	{
		Count += bOpened ? 1 : 0;
	}
	return Count;
}

bool UWHChoiceRoomComponent::CanCompleteRoom(int32 SlotIndex) const
{
	return GetOwner() && GetOwner()->HasAuthority() && !bExitPortalsPlaced
		&& OpenedRooms.IsValidIndex(SlotIndex) && OpenedRooms[SlotIndex]
		&& AssignedTypes[SlotIndex] == EWHChoiceRoomType::Clear
		&& SelectedSlot == INDEX_NONE;
}

bool UWHChoiceRoomComponent::CompleteRoom(int32 SlotIndex)
{
	if (!CanCompleteRoom(SlotIndex))
	{
		return false;
	}
	FTransform PortalTransform;
	const FName PortalPointName = Rooms[SlotIndex].PortalSpawnPointName;
	if (PortalPointName.IsNone())
	{
		AWHChoiceRoomButton* Button = ActiveClearButton.Get();
		if (!Button)
		{
			return false;
		}
		PortalTransform = PortalRelativeToButton * Button->GetActorTransform();
	}
	else
	{
		USceneComponent* Point = ResolvePoint(PortalPointName);
		if (!Point)
		{
			UE_LOG(LogTemp, Error, TEXT("[WHChoiceRoom] Portal point '%s' was not found"), *PortalPointName.ToString());
			return false;
		}
		PortalTransform = Point->GetComponentTransform();
	}
	if (!PlaceExistingPortals(PortalTransform))
	{
		UE_LOG(LogTemp, Error, TEXT("[WHChoiceRoom] %s has no outgoing portal graph connections"), *GetOwner()->GetName());
		return false;
	}
	bExitPortalsPlaced = true;
	if (UWHRoomComponent* RoomComponent = ParentRoom.Get())
	{
		RoomComponent->ClearRoom();
	}
	return true;
}
