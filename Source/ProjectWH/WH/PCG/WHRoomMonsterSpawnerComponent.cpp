#include "WHRoomMonsterSpawnerComponent.h"

#include "WHRoomComponent.h"
#include "Spawning/WHMonsterSpawnExitComponent.h"
#include "Components/DungeonContentZoneComponent.h"
#include "Generation/DungeonContentSet.h"
#include "Rooms/DungeonRoomBase.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "AbilitySystemComponent.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "TimerManager.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Misc/Crc.h"

UWHRoomMonsterSpawnerComponent::UWHRoomMonsterSpawnerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UWHRoomMonsterSpawnerComponent::OnDungeonRoomPlaced_Implementation(int32 DungeonSeed, int32 RoomId)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	// Each room and spawner gets its own stream without consuming the layout stream.
	uint32 SpawnerSeed = HashCombine(GetTypeHash(DungeonSeed), FCrc::StrCrc32(TEXT("MonsterSpawner")));
	SpawnerSeed = HashCombine(SpawnerSeed, GetTypeHash(RoomId));
	SpawnerSeed = HashCombine(SpawnerSeed, FCrc::StrCrc32(*GetName()));
	RandomStream.Initialize(static_cast<int32>(SpawnerSeed));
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

TArray<UWHMonsterSpawnExitComponent*> UWHRoomMonsterSpawnerComponent::GetSpawnExits() const
{
	TArray<UWHMonsterSpawnExitComponent*> Result;
	if (!GetOwner()) return Result;
	TInlineComponentArray<UWHMonsterSpawnExitComponent*> Exits(GetOwner());
	for (const FName Name : SpawnExitComponentNames)
		for (UWHMonsterSpawnExitComponent* Exit : Exits)
			if (IsValid(Exit) && Exit->GetFName() == Name) { Result.AddUnique(Exit); break; }
	return Result;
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
		UE_LOG(LogTemp, Warning, TEXT("[WHRoomSpawner] %s cannot start: room, MonsterSet, zones or entrances unavailable"), *GetName());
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
		// 첫 웨이브만 AI를 잠시 멈춘다 (입구가 막혀 나중에 재시도로 나오는 몬스터는 제외)
		bHoldingFirstWaveAI = true;
		SpawnSequenceWave();
		bHoldingFirstWaveAI = false;
	}
	if (bSpawning && CanSpawn())
	{
		GetWorld()->GetTimerManager().SetTimer(RepeatTimerHandle, this,
			&UWHRoomMonsterSpawnerComponent::SpawnTimedWave, RepeatInterval, true);
	}
}

bool UWHRoomMonsterSpawnerComponent::CanStartSpawning() const
{
	const bool bPlacementReady = SpawnExitComponentNames.IsEmpty()
		? !GetEligibleZones().IsEmpty() : GetSpawnExits().Num() == SpawnExitComponentNames.Num();
	return !bHasStarted && CanSpawn() && MonsterSet && !MonsterSet->Entries.IsEmpty()
		&& bPlacementReady;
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

	if (!PendingEntranceSpawns.IsEmpty()) return;
	SpawnWave();
	++CompletedWaveCount;
	if (RepeatInterval <= 0.f || (MaxWaveCount > 0 && CompletedWaveCount >= MaxWaveCount))
	{
		// A final wave may still be waiting for a clear entrance. Explicit StopSpawning cancels it.
		bSpawning = false;
		GetWorld()->GetTimerManager().ClearTimer(RepeatTimerHandle);
	}
}

AWHMonsterCharacterBase* UWHRoomMonsterSpawnerComponent::TrySpawnFromEntrances(TSubclassOf<AWHMonsterCharacterBase> MonsterClass)
{
	const TArray<UWHMonsterSpawnExitComponent*> Exits = GetSpawnExits();
	if (Exits.IsEmpty() || Exits.Num() != SpawnExitComponentNames.Num()) return nullptr;
	const int32 FirstExit = RandomStream.RandRange(0, Exits.Num() - 1);
	for (int32 Offset = 0; Offset < Exits.Num(); ++Offset)
		if (AWHMonsterCharacterBase* Monster = Exits[(FirstExit + Offset) % Exits.Num()]->SpawnMonster(MonsterClass))
		{
			if (bHoldingFirstWaveAI) HoldMonsterAI(Monster, FirstWaveAIDelaySeconds);
			SpawnedMonsters.Add(Monster);
			RoomComponent->RegisterRoomMonster(Monster);
			return Monster;
		}
	return nullptr;
}

void UWHRoomMonsterSpawnerComponent::RetryPendingEntranceSpawns()
{
	if (!CanSpawn() || (SourceActorClass && (!IsValid(SpawnedSourceActor) || bSourceDefeated)))
	{
		StopSpawning();
		return;
	}
	if (!PendingEntranceSpawns.IsEmpty() && (MaxLivingMonsters <= 0 || CountLivingSpawnedMonsters() < MaxLivingMonsters))
		if (TrySpawnFromEntrances(PendingEntranceSpawns[0])) PendingEntranceSpawns.RemoveAt(0);
	if (PendingEntranceSpawns.IsEmpty()) GetWorld()->GetTimerManager().ClearTimer(EntranceRetryTimerHandle);
}

int32 UWHRoomMonsterSpawnerComponent::SpawnWave()
{
	if (!CanSpawn() || !MonsterSet || MonsterSet->Entries.IsEmpty()
		|| (SourceActorClass && (!IsValid(SpawnedSourceActor) || bSourceDefeated)))
	{
		return 0;
	}

	if (!SpawnExitComponentNames.IsEmpty())
	{
		// Backpressure: retain one blocked wave rather than accumulating waves or releasing a burst.
		if (!PendingEntranceSpawns.IsEmpty()) return 0;
		const TArray<UWHMonsterSpawnExitComponent*> Exits = GetSpawnExits();
		if (Exits.Num() != SpawnExitComponentNames.Num())
		{
			UE_LOG(LogTemp, Warning, TEXT("[WHRoomSpawner] %s has missing or duplicate entrance names"), *GetName());
			return 0;
		}
		const int32 MinCount = FMath::Max(0, MinSpawnCount);
		const int32 TargetCount = RandomStream.RandRange(MinCount, FMath::Max(MinCount, MaxSpawnCount));
		int32 SpawnedCount = 0;
		int32 LivingCount = MaxLivingMonsters > 0 ? CountLivingSpawnedMonsters() : 0;
		for (int32 Index = 0; Index < TargetCount; ++Index)
		{
			if (MaxLivingMonsters > 0 && LivingCount + PendingEntranceSpawns.Num() >= MaxLivingMonsters) break;
			const TSubclassOf<AActor> Class = MonsterSet->PickRandomContentClass(RandomStream);
			if (!Class || !Class->IsChildOf(AWHMonsterCharacterBase::StaticClass())) continue;
			if (TrySpawnFromEntrances(Class.Get()))
			{
				++SpawnedCount;
				++LivingCount;
			}
			else if (bRetryBlockedEntranceSpawns) PendingEntranceSpawns.Add(Class.Get());
		}
		if (!PendingEntranceSpawns.IsEmpty())
			GetWorld()->GetTimerManager().SetTimer(EntranceRetryTimerHandle, this,
				&UWHRoomMonsterSpawnerComponent::RetryPendingEntranceSpawns, FMath::Max(.1f, EntranceRetryInterval), true);
		return SpawnedCount;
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
				if (bHoldingFirstWaveAI) HoldMonsterAI(Monster, FirstWaveAIDelaySeconds);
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

void UWHRoomMonsterSpawnerComponent::HoldMonsterAI(AWHMonsterCharacterBase* Monster, float Seconds)
{
	if (Seconds <= 0.f || !IsValid(Monster) || !Monster->HasAuthority())
	{
		return;
	}

	// AutoPossessAI로 SpawnActor 안에서 이미 빙의·BT 시작이 끝난 상태
	AAIController* AI = Cast<AAIController>(Monster->GetController());
	UBrainComponent* Brain = AI ? AI->GetBrainComponent() : nullptr;
	if (!Brain)
	{
		return;
	}

	static const FString HoldReason = TEXT("WHRoomArrival");
	Brain->PauseLogic(HoldReason);
	AI->StopMovement();

	FTimerHandle ResumeHandle;
	Monster->GetWorldTimerManager().SetTimer(ResumeHandle, FTimerDelegate::CreateWeakLambda(Brain, [Brain]()
	{
		Brain->ResumeLogic(HoldReason);
	}), Seconds, false);
}

void UWHRoomMonsterSpawnerComponent::StopSpawning()
{
	bSpawning = false;
	bSourceSpawnFailed = false;
	PendingEntranceSpawns.Reset();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RepeatTimerHandle);
		World->GetTimerManager().ClearTimer(EntranceRetryTimerHandle);
	}
}
