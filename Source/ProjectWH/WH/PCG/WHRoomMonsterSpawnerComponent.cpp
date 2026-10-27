#include "WHRoomMonsterSpawnerComponent.h"

#include "WHRoomComponent.h"
#include "Components/DungeonContentZoneComponent.h"
#include "Generation/DungeonContentSet.h"
#include "Rooms/DungeonRoomBase.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "AbilitySystemComponent.h"
#include "TimerManager.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"

UWHRoomMonsterSpawnerComponent::UWHRoomMonsterSpawnerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UWHRoomMonsterSpawnerComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	UWHRoomComponent* Room = GetOwner()->FindComponentByClass<UWHRoomComponent>();
	if (!Room)
	{
		UE_LOG(LogTemp, Error, TEXT("[WHRoomSpawner] %s must be attached to a room with UWHRoomComponent"), *GetName());
		return;
	}

	RoomComponent = Room;
	RandomStream.Initialize(FMath::Rand());
	Room->OnRoomStateChanged.AddUObject(this, &UWHRoomMonsterSpawnerComponent::HandleRoomStateChanged);
	HandleRoomStateChanged(Room);
}

void UWHRoomMonsterSpawnerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopSpawning();
	if (IsValid(SpawnedSourceActor))
	{
		SpawnedSourceActor->OnDestroyed.RemoveDynamic(this, &UWHRoomMonsterSpawnerComponent::HandleSourceActorDestroyed);
	}
	UnbindSourceDeath();
	if (UWHRoomComponent* Room = RoomComponent.Get())
	{
		Room->OnRoomStateChanged.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void UWHRoomMonsterSpawnerComponent::HandleRoomStateChanged(UWHRoomComponent* Room)
{
	if (Room != RoomComponent.Get())
	{
		return;
	}
	if (Room->GetRoomState() == EWHRoomStateType::Active)
	{
		if (bSpawnOnRoomStart && !bStartByTimedCombatRule && SpawnerNumber == 0)
		{
			StartSpawning();
		}
	}
	else
	{
		StopSpawning();
	}
}

bool UWHRoomMonsterSpawnerComponent::CanSpawn() const
{
	const UWHRoomComponent* Room = RoomComponent.Get();
	return GetOwner() && GetOwner()->HasAuthority() && Room
		&& Room->GetRoomState() == EWHRoomStateType::Active;
}

TArray<UDungeonContentZoneComponent*>
UWHRoomMonsterSpawnerComponent::GetEligibleZones() const
{
	TArray<UDungeonContentZoneComponent*> Zones;

	const ADungeonRoomBase* Room =
		Cast<ADungeonRoomBase>(GetOwner());

	if (!Room)
	{
		return Zones;
	}

	for (UDungeonContentZoneComponent* Zone :
		 Room->GetContentZones(EDungeonContentCategoryType::Monster))
	{
		if (!IsValid(Zone))
		{
			continue;
		}

		if (!ZoneTag.IsNone()
			&& !Zone->ComponentHasTag(ZoneTag))
		{
			continue;
		}

		if (!ZoneComponentName.IsNone()
			&& Zone->GetFName() != ZoneComponentName)
		{
			continue;
		}

		Zones.Add(Zone);
	}

	return Zones;
}

int32 UWHRoomMonsterSpawnerComponent::CountLivingSpawnedMonsters() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AWHMonsterCharacterBase>& Monster : SpawnedMonsters)
	{
		if (Monster.IsValid() && !Monster->IsDead())
		{
			++Count;
		}
	}
	return Count;
}

void UWHRoomMonsterSpawnerComponent::StartSpawning()
{
	if (bHasStarted)
	{
		return;
	}
	if (!CanStartSpawning())
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHRoomSpawner] %s cannot start: room, MonsterSet, or Monster zones unavailable"), *GetName());
		return;
	}
	if (SourceActorClass)
	{
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.Owner = GetOwner();
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FTransform SourceWorldTransform = SourceRelativeTransform * GetOwner()->GetActorTransform();
		AActor* Source = GetWorld()->SpawnActor<AActor>(SourceActorClass, SourceWorldTransform, SpawnParameters);
		if (!IsValid(Source) || Source->IsActorBeingDestroyed())
		{
			bSourceSpawnFailed = true;
			UE_LOG(LogTemp, Error, TEXT("[WHRoomSpawner] %s could not spawn source actor %s"),
				*GetName(), *GetNameSafe(SourceActorClass.Get()));
			return;
		}
		bSourceSpawnFailed = false;
		bSourceDefeated = false;
		SpawnedSourceActor = Source;
		Source->OnDestroyed.AddDynamic(this, &UWHRoomMonsterSpawnerComponent::HandleSourceActorDestroyed);
		if (AWHMonsterCharacterBase* SourceMonster = Cast<AWHMonsterCharacterBase>(Source))
		{
			SourceDeadTag = FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"), false);
			if (UAbilitySystemComponent* ASC = SourceMonster->GetAbilitySystemComponent(); ASC && SourceDeadTag.IsValid())
			{
				SourceAbilitySystem = ASC;
				SourceDeadTagHandle = ASC->RegisterGameplayTagEvent(SourceDeadTag, EGameplayTagEventType::NewOrRemoved)
					.AddUObject(this, &UWHRoomMonsterSpawnerComponent::HandleSourceDeadTag);
			}
			RoomComponent->RegisterRoomMonster(SourceMonster);
			bSourceDefeated = !IsValid(SpawnedSourceActor) || SourceMonster->IsDead();
		}
		else
		{
			RoomComponent->AddRoomActor(Source);
		}
	}

	bHasStarted = true;
	bSpawning = (!SourceActorClass || IsValid(SpawnedSourceActor)) && !bSourceDefeated;
	CompletedWaveCount = 0;
	if (bSpawning)
	{
		SpawnSequenceWave();
	}
	if (bSpawning && CanSpawn())
	{
		GetWorld()->GetTimerManager().SetTimer(RepeatTimerHandle, this,
			&UWHRoomMonsterSpawnerComponent::SpawnTimedWave, RepeatInterval, true);
	}
}

bool UWHRoomMonsterSpawnerComponent::CanStartSpawning() const
{
	return !bHasStarted && CanSpawn() && MonsterSet && !MonsterSet->Entries.IsEmpty()
		&& !GetEligibleZones().IsEmpty();
}

void UWHRoomMonsterSpawnerComponent::HandleSourceActorDestroyed(AActor* DestroyedActor)
{
	if (DestroyedActor != SpawnedSourceActor)
	{
		return;
	}
	SpawnedSourceActor = nullptr;
	UnbindSourceDeath();
	StopSpawning();
}

void UWHRoomMonsterSpawnerComponent::HandleSourceDeadTag(FGameplayTag, int32 Count)
{
	if (Count > 0 && Cast<AWHMonsterCharacterBase>(SpawnedSourceActor))
	{
		bSourceDefeated = true;
		StopSpawning();
	}
}

void UWHRoomMonsterSpawnerComponent::UnbindSourceDeath()
{
	if (SourceAbilitySystem.IsValid() && SourceDeadTag.IsValid() && SourceDeadTagHandle.IsValid())
	{
		SourceAbilitySystem->RegisterGameplayTagEvent(SourceDeadTag, EGameplayTagEventType::NewOrRemoved)
			.Remove(SourceDeadTagHandle);
	}
	SourceAbilitySystem.Reset();
	SourceDeadTag = FGameplayTag();
	SourceDeadTagHandle.Reset();
}

void UWHRoomMonsterSpawnerComponent::SpawnTimedWave()
{
	SpawnSequenceWave();
}

void UWHRoomMonsterSpawnerComponent::SpawnSequenceWave()
{
	if (!bSpawning || bSourceDefeated || !CanSpawn())
	{
		StopSpawning();
		return;
	}

	SpawnWave();
	++CompletedWaveCount;
	if (RepeatInterval <= 0.f || (MaxWaveCount > 0 && CompletedWaveCount >= MaxWaveCount))
	{
		StopSpawning();
	}
}

int32 UWHRoomMonsterSpawnerComponent::SpawnWave()
{
	if (!CanSpawn() || !MonsterSet || MonsterSet->Entries.IsEmpty()
		|| (SourceActorClass && (!IsValid(SpawnedSourceActor) || bSourceDefeated)))
	{
		return 0;
	}

	const TArray<UDungeonContentZoneComponent*> Zones = GetEligibleZones();
	if (Zones.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHRoomSpawner] %s has no matching Monster zones (tag: %s)"),
			*GetName(), *ZoneTag.ToString());
		return 0;
	}

	const int32 MinCount = FMath::Max(0, MinSpawnCount);
	const int32 TargetCount = RandomStream.RandRange(MinCount, FMath::Max(MinCount, MaxSpawnCount));
	int32 SpawnedCount = 0;
	int32 LivingCount = MaxLivingMonsters > 0 ? CountLivingSpawnedMonsters() : 0;
	for (int32 Index = 0; Index < TargetCount; ++Index)
	{
		if (MaxLivingMonsters > 0 && LivingCount >= MaxLivingMonsters)
		{
			break;
		}

		const TSubclassOf<AActor> MonsterClass = MonsterSet->PickRandomContentClass(RandomStream);
		if (!MonsterClass || !MonsterClass->IsChildOf(AWHMonsterCharacterBase::StaticClass()))
		{
			UE_LOG(LogTemp, Warning, TEXT("[WHRoomSpawner] %s MonsterSet contains a non-monster class: %s"),
				*GetName(), *GetNameSafe(MonsterClass.Get()));
			continue;
		}

		const int32 FirstZone = RandomStream.RandRange(0, Zones.Num() - 1);
		for (int32 ZoneOffset = 0; ZoneOffset < Zones.Num(); ++ZoneOffset)
		{
			UDungeonContentZoneComponent* Zone = Zones[(FirstZone + ZoneOffset) % Zones.Num()];
			FVector SpawnPoint;
			if (!Zone->FindSpawnPoint(RandomStream, ClearanceRadius, MaxPlacementAttempts, FloorSearchDepth, SpawnPoint))
			{
				continue;
			}

			float Yaw = GetOwner()->GetActorRotation().Yaw + SpawnYaw;
			switch (SpawnRotationMode)
			{
			case EWHMonsterSpawnRotationMode::ZoneForward:
				Yaw = Zone->GetComponentRotation().Yaw;
				break;
			case EWHMonsterSpawnRotationMode::Random:
				Yaw = RandomStream.FRandRange(-180.f, 180.f);
				break;
			case EWHMonsterSpawnRotationMode::RoomRelative:
			default:
				break;
			}

			FVector SpawnLocation = SpawnPoint;

			const AWHMonsterCharacterBase* Defaults = Cast<AWHMonsterCharacterBase>(MonsterClass->GetDefaultObject());

			if (Defaults)
			{
				if (const UCapsuleComponent* Capsule = Defaults->GetCapsuleComponent())
				{
					SpawnLocation.Z += Capsule->GetScaledCapsuleHalfHeight() + 2.f;
				}
			}

			AWHMonsterCharacterBase* Monster =
				Cast<AWHMonsterCharacterBase>(GetWorld()->SpawnActor<AActor>(MonsterClass,FTransform(FRotator(0.f, Yaw, 0.f),SpawnLocation)));
			if (Monster)
			{
				SpawnedMonsters.Add(Monster);
				RoomComponent->RegisterRoomMonster(Monster);
				++SpawnedCount;
				++LivingCount;
				break;
			}
		}
	}
	return SpawnedCount;
}

void UWHRoomMonsterSpawnerComponent::StopSpawning()
{
	bSpawning = false;
	bSourceSpawnFailed = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RepeatTimerHandle);
	}
}
