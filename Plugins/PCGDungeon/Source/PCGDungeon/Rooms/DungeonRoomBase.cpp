#include "Rooms/DungeonRoomBase.h"
#include "Components/BoxComponent.h"
#include "Components/DungeonExitPointComponent.h"
#include "Components/DungeonContentZoneComponent.h"

ADungeonRoomBase::ADungeonRoomBase()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	// Level geometry spawned at runtime — must not vanish on a client that is far from it.
	bAlwaysRelevant = true;

	USceneComponent* SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	MeshAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("MeshAnchor"));
	MeshAnchor->SetupAttachment(SceneRoot);

	OverlapVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("OverlapVolume"));
	OverlapVolume->SetupAttachment(SceneRoot);
	OverlapVolume->SetBoxExtent(FVector(500.f, 500.f, 250.f));
	OverlapVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	OverlapVolume->SetCollisionObjectType(ECC_WorldDynamic);
	OverlapVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	OverlapVolume->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);

	RoomBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("RoomBounds"));
	RoomBounds->SetupAttachment(SceneRoot);
	RoomBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RoomBounds->SetBoxExtent(FVector(500.f, 500.f, 250.f));
}

void ADungeonRoomBase::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	RebuildOverlapVolume();
	if (!bUseCustomRoomBounds)
	{
		RoomBounds->SetRelativeLocation(FVector(RoomDimensions.Depth * 0.5f, 0.f, RoomDimensions.Height * 0.5f));
		RoomBounds->SetBoxExtent(FVector(RoomDimensions.Depth * 0.5f, RoomDimensions.Width * 0.5f, RoomDimensions.Height * 0.5f));
	}
	RebuildExitPoints();
}

TArray<UDungeonExitPointComponent*> ADungeonRoomBase::GetExitPoints() const
{
	TArray<UDungeonExitPointComponent*> ExitPoints;
	ExitPoints.Reserve(GeneratedExitPoints.Num());
	for (const TObjectPtr<UDungeonExitPointComponent>& Exit : GeneratedExitPoints)
	{
		if (IsValid(Exit))
		{
			ExitPoints.Add(Exit);
		}
	}
	return ExitPoints;
}

TArray<AActor*> ADungeonRoomBase::GetOverlappingRooms() const
{
	TArray<AActor*> OverlappingActors;
	OverlapVolume->GetOverlappingActors(OverlappingActors, ADungeonRoomBase::StaticClass());
	OverlappingActors.Remove(const_cast<ADungeonRoomBase*>(this));
	return OverlappingActors;
}

TArray<UDungeonContentZoneComponent*> ADungeonRoomBase::GetContentZones(EDungeonContentCategoryType Category) const
{
	TArray<UDungeonContentZoneComponent*> AllZones;
	GetComponents<UDungeonContentZoneComponent>(AllZones);
	AllZones.RemoveAll([Category](const UDungeonContentZoneComponent* Zone)
	{
		return Zone->Category != Category;
	});
	return AllZones;
}

void ADungeonRoomBase::RebuildOverlapVolume()
{
	const FDungeonRoomDimensionsStruct& Dims = RoomDimensions;

	// Margin keeps two connected rooms' volumes from reaching past the shared exit and overlapping
	// each other — see ComputeSideTransform: Back sits at local X=0, Front at local X=Depth.
	constexpr float ConnectionMargin = 0.9f;

	OverlapVolume->SetRelativeLocation(FVector(Dims.Depth * 0.5f, 0.f, Dims.Height * 0.5f));
	OverlapVolume->SetBoxExtent(FVector(Dims.Depth * 0.5f * ConnectionMargin, Dims.Width * 0.5f * ConnectionMargin, Dims.Height * 0.5f));
}

// Each exit's rotation must face AWAY from the room's own body (outward), not into it — an inward-facing
// exit snaps the next room's origin onto this room's own footprint and they always overlap.
FTransform ADungeonRoomBase::ComputeSideTransform(EDungeonRoomSideType Side) const
{
	const FDungeonRoomDimensionsStruct& Dims = RoomDimensions;

	switch (Side)
	{
	case EDungeonRoomSideType::Back:
		return FTransform(FRotator(0.f, 180.f, 0.f), FVector(0.f, 0.f, 0.f));
	case EDungeonRoomSideType::Front:
		return FTransform(FRotator(0.f, 0.f, 0.f), FVector(Dims.Depth, 0.f, 0.f));
	case EDungeonRoomSideType::Left:
		return FTransform(FRotator(0.f, -90.f, 0.f), FVector(Dims.Depth * 0.5f, -Dims.Width * 0.5f, 0.f));
	case EDungeonRoomSideType::Right:
		return FTransform(FRotator(0.f, 90.f, 0.f), FVector(Dims.Depth * 0.5f, Dims.Width * 0.5f, 0.f));
	default:
		checkNoEntry();
		return FTransform::Identity;
	}
}

void ADungeonRoomBase::RebuildExitPoints()
{
	for (UDungeonExitPointComponent* OldExit : GeneratedExitPoints)
	{
		if (IsValid(OldExit))
		{
			OldExit->DestroyComponent();
		}
	}
	GeneratedExitPoints.Reset();

	for (EDungeonRoomSideType Side : ExitSides)
	{
		UDungeonExitPointComponent* NewExit = NewObject<UDungeonExitPointComponent>(this, NAME_None, RF_Transactional);
		NewExit->SetupAttachment(GetRootComponent());
		NewExit->RegisterComponent();
		NewExit->SetRelativeTransform(ComputeSideTransform(Side));
		NewExit->Side = Side;
		GeneratedExitPoints.Add(NewExit);
	}
}
