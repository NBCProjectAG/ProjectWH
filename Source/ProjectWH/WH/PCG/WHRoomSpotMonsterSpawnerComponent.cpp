#include "WHRoomSpotMonsterSpawnerComponent.h"

#include "WHMonsterSpawnSpotComponent.h"
#include "WHRoomMonsterSpawnerComponent.h"
#include "WHRoomComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "Components/CapsuleComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"

UWHRoomSpotMonsterSpawnerComponent::UWHRoomSpotMonsterSpawnerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UWHRoomSpotMonsterSpawnerComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	UWHRoomComponent* Room = GetOwner()->FindComponentByClass<UWHRoomComponent>();
	if (!Room)
	{
		UE_LOG(LogTemp, Error, TEXT("[WHSpotSpawner] %s needs a room component"), *GetName());
		return;
	}
	RoomComponent = Room;
	Room->OnRoomStateChanged.AddUObject(this, &UWHRoomSpotMonsterSpawnerComponent::HandleRoomStateChanged);
	HandleRoomStateChanged(Room);
}

void UWHRoomSpotMonsterSpawnerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWHRoomComponent* Room = RoomComponent.Get())
	{
		Room->OnRoomStateChanged.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void UWHRoomSpotMonsterSpawnerComponent::HandleRoomStateChanged(UWHRoomComponent* Room)
{
	if (Room == RoomComponent.Get() && Room->GetRoomState() == EWHRoomStateType::Active
		&& bSpawnOnRoomStart && SpawnerNumber == 0)
	{
		StartSpawning();
	}
}

TArray<UWHMonsterSpawnSpotComponent*> UWHRoomSpotMonsterSpawnerComponent::GetEligibleSpots() const
{
	TArray<UWHMonsterSpawnSpotComponent*> Spots;
	if (AActor* Owner = GetOwner())
	{
		Owner->GetComponents<UWHMonsterSpawnSpotComponent>(Spots);
	}
	Spots.RemoveAll([this](const UWHMonsterSpawnSpotComponent* Spot)
	{
		return !IsValid(Spot) || Spot->SpawnGroup != SpawnGroup || !Spot->MonsterClass;
	});
	Spots.Sort([](const UWHMonsterSpawnSpotComponent& A, const UWHMonsterSpawnSpotComponent& B)
	{
		return A.GetName() < B.GetName();
	});
	return Spots;
}

bool UWHRoomSpotMonsterSpawnerComponent::CanStartSpawning() const
{
	const UWHRoomComponent* Room = RoomComponent.Get();
	return !bHasStarted && GetOwner() && GetOwner()->HasAuthority() && Room
		&& Room->GetRoomState() == EWHRoomStateType::Active && !GetEligibleSpots().IsEmpty();
}

bool UWHRoomSpotMonsterSpawnerComponent::HasPendingActivation() const
{
	return bBlockRoomClearUntilStarted && (!bSpawnOnRoomStart || SpawnerNumber > 0)
		&& CanStartSpawning();
}

int32 UWHRoomSpotMonsterSpawnerComponent::StartSpawning()
{
	if (!CanStartSpawning())
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHSpotSpawner] %s cannot start: room inactive, already started, or no configured spots"), *GetName());
		return 0;
	}

	bHasStarted = true;
	int32 SpawnedCount = 0;
	for (UWHMonsterSpawnSpotComponent* Spot : GetEligibleSpots())
	{
		const AWHMonsterCharacterBase* Defaults = Spot->MonsterClass->GetDefaultObject<AWHMonsterCharacterBase>();
		FTransform SpawnTransform = Spot->GetComponentTransform();
		if (Defaults && Defaults->GetCapsuleComponent())
		{
			// Spots are placed on the floor, while Character actors are positioned at their capsule center.
			SpawnTransform.AddToTranslation(FVector(0.f, 0.f,
				Defaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f));
		}

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
		AWHMonsterCharacterBase* Monster = GetWorld()->SpawnActor<AWHMonsterCharacterBase>(
			Spot->MonsterClass, SpawnTransform, Params);
		if (!Monster)
		{
			UE_LOG(LogTemp, Warning, TEXT("[WHSpotSpawner] %s could not spawn %s at %s (location: %s)"),
				*GetName(), *GetNameSafe(Spot->MonsterClass.Get()), *GetNameSafe(Spot),
				*SpawnTransform.GetLocation().ToString());

			if (Defaults && Defaults->GetCapsuleComponent())
			{
				const UCapsuleComponent* Capsule = Defaults->GetCapsuleComponent();
				FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(WHSpotSpawnBlockers), false);
				FCollisionResponseParams ResponseParams;
				Capsule->InitSweepCollisionParams(QueryParams, ResponseParams);

				TArray<FOverlapResult> Overlaps;
				GetWorld()->OverlapMultiByChannel(Overlaps, SpawnTransform.GetLocation(),
					SpawnTransform.GetRotation(), Capsule->GetCollisionObjectType(),
					Capsule->GetCollisionShape(), QueryParams, ResponseParams);

				int32 BlockerCount = 0;
				for (const FOverlapResult& Overlap : Overlaps)
				{
					if (!Overlap.bBlockingHit)
					{
						continue;
					}

					const UPrimitiveComponent* BlockingComponent = Overlap.GetComponent();
					UE_LOG(LogTemp, Warning,
						TEXT("[WHSpotSpawner] %s blocked by actor %s, component %s (profile: %s)"),
						*GetNameSafe(Spot), *GetPathNameSafe(Overlap.GetActor()),
						*GetPathNameSafe(BlockingComponent),
						BlockingComponent ? *BlockingComponent->GetCollisionProfileName().ToString() : TEXT("None"));
					++BlockerCount;
				}
				if (BlockerCount == 0)
				{
					UE_LOG(LogTemp, Warning,
						TEXT("[WHSpotSpawner] %s: capsule overlap query found no blocking component"),
						*GetNameSafe(Spot));
				}
			}
			continue;
		}
		// 스팟 스포너는 한 번만 스폰하므로 전부 첫 웨이브
		UWHRoomMonsterSpawnerComponent::HoldMonsterAI(Monster, FirstWaveAIDelaySeconds);
		RoomComponent->RegisterRoomMonster(Monster);
		++SpawnedCount;
	}
	return SpawnedCount;
}
