#include "WHRoomComponent.h"
#include "WHRoomClearRule.h"
#include "WHRoomMonsterSpawnerComponent.h"
#include "WHRoomSpotMonsterSpawnerComponent.h"
#include "WH/Interaction/WHRoomSpawnerChoice.h"
#include "WH/Interaction/WHRoomCompletionButton.h"
#include "Components/BoxComponent.h"
#include "Components/ChildActorComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Rooms/DungeonRoomBase.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/Core/WHPlayerController.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "TimerManager.h"

namespace
{
	template <typename T>
	TInlineComponentArray<T*> GetMatchingSpawners(AActor* RoomActor, int32 SpawnerNumber)
	{
		TInlineComponentArray<T*> Spawners(RoomActor);
		Spawners.RemoveAll([SpawnerNumber](const T* Spawner)
		{
			return !IsValid(Spawner) || Spawner->GetSpawnerNumber() != SpawnerNumber;
		});
		return Spawners;
	}

	bool IsRoomMonsterAlive(const AActor* Monster)
	{
		if (!IsValid(Monster))
		{
			return false;
		}
		const AWHMonsterCharacterBase* WHMonster = Cast<AWHMonsterCharacterBase>(Monster);
		return !WHMonster || !WHMonster->IsDead();
	}
}

UWHRoomComponent::UWHRoomComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

FName UWHRoomComponent::GetDungeonRoomType_Implementation() const
{
	return FName(StaticEnum<EWHRoomType>()->GetNameStringByValue(static_cast<int64>(RoomType)));
}

void UWHRoomComponent::BeginPlay()
{
	Super::BeginPlay();

	ADungeonRoomBase* Room = Cast<ADungeonRoomBase>(GetOwner());
	if (Room)
	{
		// 모든 방이 생성될 때 자동 활성화된 이펙트를 즉시 정리한다. 늦게 복제된 방도 현재 방이면 다시 켠다.
		bool bCurrentRoom = false;
		bool bCandelabraStarted = false;
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			const AWHPlayerController* PC = Cast<AWHPlayerController>(It->Get());
			bCurrentRoom |= PC && PC->IsLocalController() && PC->GetActiveTorchRoom() == Room;
			bCandelabraStarted |= PC && PC->IsLocalController() && PC->GetStartedCandelabraRoom() == Room;
		}
		SetCaveTorchEffectsActive(Room, bCurrentRoom, bCandelabraStarted);
	}
	if (!Room || !Room->HasAuthority() || !Room->OverlapVolume)
	{
		return;
	}

	// OverlapVolume은 원래 방끼리 겹침 검사(WorldDynamic)만 한다 — 서버에서만 폰 감지를 추가
	Room->OverlapVolume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Room->OverlapVolume->OnComponentBeginOverlap.AddDynamic(this, &UWHRoomComponent::OnRoomBeginOverlap);
}

void UWHRoomComponent::SetCaveTorchEffectsActive(AActor* RoomActor, bool bActive, bool bCandelabraStarted)
{
	if (!IsValid(RoomActor))
	{
		return;
	}

	TArray<AActor*> ChildActors;
	RoomActor->GetAllChildActors(ChildActors, true);
	for (AActor* ChildActor : ChildActors)
	{
		if (!IsValid(ChildActor))
		{
			continue;
		}
		const FString ChildClassPath = ChildActor->GetClass()->GetPathName();
		const bool bCaveTorch = ChildClassPath ==
			TEXT("/Game/WH/Maps/Environment/Cave/CaveStandTorch/BP_WHCaveStandTorch.BP_WHCaveStandTorch_C");
		const bool bVillageStreetLight = ChildClassPath ==
			TEXT("/Game/WH/Maps/Environment/Villige/BP_WHVillageStreetLight.BP_WHVillageStreetLight_C");
		const bool bVillageCandelabra = ChildClassPath ==
			TEXT("/Game/WH/Maps/Environment/Villige/BP_Candelabra.BP_Candelabra_C");
		if (!bCaveTorch && !bVillageStreetLight && !bVillageCandelabra)
		{
			continue;
		}

		if (bCaveTorch)
		{
			if (UNiagaraComponent* Flame = ChildActor->FindComponentByClass<UNiagaraComponent>())
			{
				if (bActive)
				{
					Flame->SetVisibility(true);
					Flame->Activate(true);
				}
				else
				{
					Flame->DeactivateImmediate();
					Flame->SetVisibility(false);
				}
			}
		}
		if (bVillageCandelabra)
		{
			const bool bCandleActive = bActive && bCandelabraStarted;
			TArray<UStaticMeshComponent*> CandleMeshes;
			ChildActor->GetComponents<UStaticMeshComponent>(CandleMeshes);
			for (UStaticMeshComponent* CandleMesh : CandleMeshes)
			{
				UStaticMesh* CurrentMesh = CandleMesh ? CandleMesh->GetStaticMesh() : nullptr;
				if (!CurrentMesh || !CurrentMesh->GetPathName().StartsWith(
					TEXT("/Game/Fab/GameReadyCandles/Meshes/SM_Candle_")))
				{
					continue;
				}

				const FString CurrentName = CurrentMesh->GetName();
				const bool bHasFlame = !CurrentName.EndsWith(TEXT("_NoFlame"));
				if (bHasFlame == bCandleActive)
				{
					continue;
				}

				const FString LitName = bHasFlame ? CurrentName : CurrentName.LeftChop(8);
				const FString DesiredName = bCandleActive ? LitName : LitName + TEXT("_NoFlame");
				const FString DesiredPath = FString::Printf(
					TEXT("/Game/Fab/GameReadyCandles/Meshes/%s.%s"), *DesiredName, *DesiredName);
				if (UStaticMesh* DesiredMesh = LoadObject<UStaticMesh>(nullptr, *DesiredPath))
				{
					CandleMesh->SetStaticMesh(DesiredMesh);
				}
				else
				{
					UE_LOG(LogTemp, Warning, TEXT("[WHRoom] Missing candelabra candle mesh: %s"), *DesiredPath);
				}
			}
		}
		if (UPointLightComponent* FlameLight = ChildActor->FindComponentByClass<UPointLightComponent>())
		{
			FlameLight->SetVisibility(bVillageCandelabra ? bActive && bCandelabraStarted : bActive);
		}
	}
}

void UWHRoomComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelSpawnerGroupStart();
	if (ClearRule && RoomState == EWHRoomStateType::Active)
	{
		ClearRule->EndRule();
	}

	// 방이 사라지면(다음 층 생성) 방 시작 후 스폰된 것도 같이 치운다
	for (const TWeakObjectPtr<AActor>& Actor : RoomActors)
	{
		if (Actor.IsValid())
		{
			Actor->Destroy();
		}
	}
	RoomActors.Reset();

	Super::EndPlay(EndPlayReason);
}

void UWHRoomComponent::InitRoom(const TArray<AActor*>& InMonsters)
{
	CancelSpawnerGroupStart();
	bInitialized = true;
	bRoomStartRequested = false;
	bStartTriggerActivated = false;
	RoomState = EWHRoomStateType::Unvisited;
	CompletionResult = EWHRoomCompletionResultType::None;
	SelectedSpawnerNumber = 0;
	bCombatStarted = false;
	Monsters.Reset();
	for (AActor* Monster : InMonsters)
	{
		RegisterRoomMonster(Monster);
	}
	OnRoomInitialized.Broadcast(this);
}

bool UWHRoomComponent::ConfigureManualClearRule()
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || RoomState != EWHRoomStateType::Unvisited) return false;
	ClearRule = NewObject<UWHRoomClearRule_Manual>(this);
	return true;
}

void UWHRoomComponent::StartRoom()
{
	AActor* Owner = GetOwner();

	if (!Owner
		|| !Owner->HasAuthority()
		|| !bInitialized
		|| RoomState != EWHRoomStateType::Unvisited)
	{
		return;
	}

	// 테스트 생성기나 방 이동 코드가 시작을 요청해도,
	// 위치 조건을 사용하는 방은 여기에서 대기한다.
	if (bRequireStartTrigger && !bStartTriggerActivated)
	{
		if (!bRoomStartRequested)
		{
			UE_LOG(
				LogTemp,
				Log,
				TEXT("[방 시작] %s: 시작 구역 조건을 기다립니다."),
				*GetNameSafe(Owner));
		}

		bRoomStartRequested = true;
		return;
	}

	bRoomStartRequested = false;
	RoomState = EWHRoomStateType::Active;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AWHPlayerController* PC = Cast<AWHPlayerController>(It->Get()))
		{
			PC->MarkCandelabraRoomStarted(Owner);
		}
	}

	UE_LOG(
		LogTemp,
		Log,
		TEXT("[WHRoom] %s started (%s)"),
		*GetNameSafe(Owner),
		*UEnum::GetValueAsString(RoomType));

	BroadcastRoomMessage(WHMessageTags::Room_Started);
	OnRoomStateChanged.Broadcast(this);

	// 시작 알림 처리 중 방이 종료된 경우에는 진행하지 않는다.
	if (RoomState != EWHRoomStateType::Active)
	{
		return;
	}

	if (!GetLivingRoomMonsters().IsEmpty())
	{
		NotifyCombatStarted();
	}

	if (RoomState != EWHRoomStateType::Active)
	{
		return;
	}

	if (!ClearRule)
	{
		ClearRoom();
		return;
	}

	ClearRule->BeginRule();
}

void UWHRoomComponent::ClearRoom()
{
	FinishRoom(EWHRoomCompletionResultType::Success, false);
}

void UWHRoomComponent::ClearRoomAndDespawnMonsters()
{
	FinishRoom(EWHRoomCompletionResultType::Success, true);
}

void UWHRoomComponent::CompleteRoom(EWHRoomCompletionResultType Result)
{
	FinishRoom(Result, true);
}

void UWHRoomComponent::FinishRoom(EWHRoomCompletionResultType Result, bool bDespawnLivingMonsters)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || Result == EWHRoomCompletionResultType::None)
	{
		return;
	}

	if (RoomState != EWHRoomStateType::Active)
	{
		return;
	}

	RoomState = EWHRoomStateType::Cleared;
	CancelSpawnerGroupStart();
	CompletionResult = Result;
	if (ClearRule)
	{
		ClearRule->EndRule();
	}
	if (bDespawnLivingMonsters)
	{
		for (AActor* Monster : GetLivingRoomMonsters())
		{
			Monster->Destroy(); // 사망/루팅/처치 기록을 발생시키지 않는다
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[WHRoom] %s cleared"), *GetNameSafe(GetOwner()));
	BroadcastRoomMessage(WHMessageTags::Room_Cleared);
	OnRoomCompleted.Broadcast(this, Result);
	OnRoomStateChanged.Broadcast(this);
}

void UWHRoomComponent::RegisterRoomMonster(AActor* Monster)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !IsValid(Monster))
	{
		return;
	}
	if (RoomState == EWHRoomStateType::Cleared)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHRoom] %s tried to register %s after the room was cleared"),
			*GetNameSafe(GetOwner()), *GetNameSafe(Monster));
		Monster->Destroy();
		return;
	}

	Monsters.AddUnique(Monster);
	AddRoomActor(Monster);
	OnRoomMonsterRegistered.Broadcast(Monster);
	if (RoomState == EWHRoomStateType::Active && IsRoomMonsterAlive(Monster))
	{
		NotifyCombatStarted();
	}
}

void UWHRoomComponent::NotifyCombatStarted()
{
	if (!bCombatStarted && GetOwner() && GetOwner()->HasAuthority() && RoomState == EWHRoomStateType::Active)
	{
		bCombatStarted = true;
		OnRoomCombatStarted.Broadcast(this);
	}
}

void UWHRoomComponent::RegisterSpawnerChoice(AWHRoomSpawnerChoice* Choice)
{
	if (GetOwner() && GetOwner()->HasAuthority() && IsValid(Choice))
	{
		SpawnerChoices.AddUnique(Choice);
	}
}

bool UWHRoomComponent::HasPendingSpawnerChoice() const
{
	if (const UWorld* World = GetWorld();
		World && World->GetTimerManager().TimerExists(SpawnerGroupStartTimer))
	{
		return true;
	}
	if (SelectedSpawnerNumber > 0)
	{
		return false;
	}
	for (const TWeakObjectPtr<AWHRoomSpawnerChoice>& Choice : SpawnerChoices)
	{
		if (Choice.IsValid())
		{
			return true;
		}
	}
	return false;
}

bool UWHRoomComponent::CanStartTimedCombat() const
{
	const UWHRoomClearRule_TimedCombat* TimedRule = Cast<UWHRoomClearRule_TimedCombat>(ClearRule);
	return TimedRule && TimedRule->CanStartFromInteraction();
}

bool UWHRoomComponent::TryStartTimedCombat()
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return false;
	}
	UWHRoomClearRule_TimedCombat* TimedRule = Cast<UWHRoomClearRule_TimedCombat>(ClearRule);
	if (!TimedRule || !TimedRule->TryStartFromInteraction())
	{
		return false;
	}
	OnRoomTimedCombatStartRequested.Broadcast(this);
	return true;
}

void UWHRoomComponent::SetCompletionButtonsEnabled(EWHRoomCompletionResultType Result, bool bEnabled)
{
	AActor* RoomActor = GetOwner();
	if (!RoomActor || !RoomActor->HasAuthority() || Result == EWHRoomCompletionResultType::None)
	{
		return;
	}

	TArray<UChildActorComponent*> ChildActors;
	RoomActor->GetComponents<UChildActorComponent>(ChildActors);
	for (UChildActorComponent* ChildActor : ChildActors)
	{
		AWHRoomCompletionButton* Button = ChildActor ? Cast<AWHRoomCompletionButton>(ChildActor->GetChildActor()) : nullptr;
		if (Button && Button->GetCompletionResult() == Result)
		{
			Button->SetButtonEnabled(bEnabled);
		}
	}
}

bool UWHRoomComponent::TrySelectSpawnerGroup(int32 SpawnerNumber, float StartDelay)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || RoomState != EWHRoomStateType::Active
		|| SpawnerNumber <= 0 || SelectedSpawnerNumber != 0)
	{
		return false;
	}

	const auto MatchingSpawners = GetMatchingSpawners<UWHRoomMonsterSpawnerComponent>(GetOwner(), SpawnerNumber);
	const auto MatchingSpotSpawners = GetMatchingSpawners<UWHRoomSpotMonsterSpawnerComponent>(GetOwner(), SpawnerNumber);
	if (MatchingSpawners.IsEmpty() && MatchingSpotSpawners.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHRoom] %s has no spawner for choice number %d"),
			*GetNameSafe(GetOwner()), SpawnerNumber);
		return false;
	}

	if (!MatchingSpawners.ContainsByPredicate([](const UWHRoomMonsterSpawnerComponent* Spawner)
	{
		return Spawner->CanStartSpawning();
	}) && !MatchingSpotSpawners.ContainsByPredicate([](const UWHRoomSpotMonsterSpawnerComponent* Spawner)
	{
		return Spawner->CanStartSpawning();
	}))
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHRoom] %s choice number %d has no usable spawner"),
			*GetNameSafe(GetOwner()), SpawnerNumber);
		return false;
	}

	SelectedSpawnerNumber = SpawnerNumber;
	const bool bDelayStart = StartDelay > 0.f;
	if (bDelayStart)
	{
		GetWorld()->GetTimerManager().SetTimer(SpawnerGroupStartTimer,
			FTimerDelegate::CreateUObject(this, &UWHRoomComponent::StartSelectedSpawnerGroup, SpawnerNumber),
			StartDelay, false);
	}
	OnRoomSpawnerGroupSelected.Broadcast(this, SpawnerNumber);
	if (!bDelayStart)
	{
		StartSelectedSpawnerGroup(SpawnerNumber);
	}
	return true;
}

void UWHRoomComponent::StartSelectedSpawnerGroup(int32 SpawnerNumber)
{
	AActor* Owner = GetOwner();
	if (!IsValid(Owner) || !Owner->HasAuthority() || RoomState != EWHRoomStateType::Active
		|| SelectedSpawnerNumber != SpawnerNumber)
	{
		return;
	}

	for (UWHRoomMonsterSpawnerComponent* Spawner : GetMatchingSpawners<UWHRoomMonsterSpawnerComponent>(Owner, SpawnerNumber))
	{
		Spawner->StartSpawning();
	}
	for (UWHRoomSpotMonsterSpawnerComponent* Spawner : GetMatchingSpawners<UWHRoomSpotMonsterSpawnerComponent>(Owner, SpawnerNumber))
	{
		Spawner->StartSpawning();
	}
}

void UWHRoomComponent::CancelSpawnerGroupStart()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SpawnerGroupStartTimer);
	}
}

TArray<AActor*> UWHRoomComponent::GetRoomMonsters() const
{
	TArray<AActor*> Result;
	for (const TWeakObjectPtr<AActor>& Monster : Monsters)
	{
		if (Monster.IsValid())
		{
			Result.Add(Monster.Get());
		}
	}
	return Result;
}

TArray<AActor*> UWHRoomComponent::GetLivingRoomMonsters() const
{
	TArray<AActor*> Result;
	for (const TWeakObjectPtr<AActor>& Monster : Monsters)
	{
		if (AActor* Actor = Monster.Get(); IsRoomMonsterAlive(Actor))
		{
			Result.Add(Actor);
		}
	}
	return Result;
}

void UWHRoomComponent::AddRoomActor(AActor* Actor)
{
	if (Actor)
	{
		RoomActors.AddUnique(Actor);
	}
}

TArray<APlayerState*> UWHRoomComponent::GetPlayersInRoom() const
{
	TArray<APlayerState*> Players;
	const ADungeonRoomBase* Room = Cast<ADungeonRoomBase>(GetOwner());
	if (!Room || !Room->OverlapVolume)
	{
		return Players;
	}

	TArray<AActor*> Overlapping;
	Room->OverlapVolume->GetOverlappingActors(Overlapping, AWHCharacter::StaticClass());
	for (AActor* Actor : Overlapping)
	{
		const AWHCharacter* Character = Cast<AWHCharacter>(Actor);
		if (Character && !Character->IsDead() && Character->GetPlayerState())
		{
			Players.Add(Character->GetPlayerState());
		}
	}
	return Players;
}

void UWHRoomComponent::BroadcastRoomMessage(FGameplayTag Channel) const
{
	FWHRoomMessageStruct Message;
	Message.Room = GetOwner();
	Message.RoomType = RoomType;
	Message.CompletionResult = Channel == WHMessageTags::Room_Cleared ? CompletionResult : EWHRoomCompletionResultType::None;
	for (APlayerState* Player : GetPlayersInRoom())
	{
		Message.Players.Add(Player);
	}
	WHMessageTags::Broadcast(this, Channel, Message);
}

void UWHRoomComponent::OnRoomBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	const APawn* Pawn = Cast<APawn>(OtherActor);
	APlayerState* Player = Pawn ? Pawn->GetPlayerState() : nullptr;
	if (!Player)
	{
		return; // 몬스터 등
	}

	bool bAlreadyVisited = false;
	VisitedPlayers.Add(Player, &bAlreadyVisited);

	UE_LOG(LogTemp, Log, TEXT("[WHRoom] %s entered %s (%s, first=%d)"), *Player->GetPlayerName(), *GetNameSafe(GetOwner()),
		*UEnum::GetValueAsString(RoomType), !bAlreadyVisited);

	FWHRoomEnteredMessageStruct Message;
	Message.Room = GetOwner();
	Message.RoomType = RoomType;
	Message.Player = Player;
	Message.bFirstVisitByPlayer = !bAlreadyVisited;
	WHMessageTags::Broadcast(this, WHMessageTags::Room_Entered, Message);
}


bool UWHRoomComponent::TryStartRoomFromTrigger()
{
	AActor* Owner = GetOwner();

	if (!Owner
		|| !Owner->HasAuthority()
		|| !bInitialized
		|| !bRequireStartTrigger
		|| !bRoomStartRequested
		|| RoomState != EWHRoomStateType::Unvisited)
	{
		return false;
	}

	bStartTriggerActivated = true;
	StartRoom();

	return RoomState != EWHRoomStateType::Unvisited;
}
