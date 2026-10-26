#include "WHRunRecordComponent.h"
#include "WH/Core/WHGameState.h"
#include "WH/Core/WHPlayerState.h"
#include "WH/Core/WHPlayerController.h"
#include "WH/Core/SaveGame/WHRunSaveGame.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Characters/WHCharacter.h"
#include "WH/PCG/WHFloorModeData.h"
#include "WH/PCG/WHRoomComponent.h"
#include "Generation/DungeonGenerator.h"
#include "Rooms/DungeonRoomBase.h"
#include "GameFramework/Pawn.h"
#include "EngineUtils.h"

UWHRunRecordComponent::UWHRunRecordComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UWHRunRecordComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!GetOwner()->HasAuthority())
	{
		return;
	}

	UGameplayMessageSubsystem& Messages = UGameplayMessageSubsystem::Get(this);
	StatReportHandle = Messages.RegisterListener(WHMessageTags::Stat_Report, this, &UWHRunRecordComponent::HandleStatReport);
	RoomClearedHandle = Messages.RegisterListener(WHMessageTags::Room_Cleared, this, &UWHRunRecordComponent::HandleRoomCleared);
	RoomEnteredHandle = Messages.RegisterListener(WHMessageTags::Room_Entered, this, &UWHRunRecordComponent::HandleRoomEntered);
}

void UWHRunRecordComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem& Messages = UGameplayMessageSubsystem::Get(this);
		Messages.UnregisterListener(StatReportHandle);
		Messages.UnregisterListener(RoomClearedHandle);
		Messages.UnregisterListener(RoomEnteredHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void UWHRunRecordComponent::HandleStatReport(FGameplayTag Channel, const FWHStatReportMessageStruct& Message)
{
	AWHPlayerState* PS = Cast<AWHPlayerState>(Message.Player);
	if (!PS)
	{
		const APawn* Pawn = Cast<APawn>(Message.Player);
		PS = Pawn ? Pawn->GetPlayerState<AWHPlayerState>() : nullptr;
	}
	if (!PS)
	{
		return;
	}

	if (WHStats::IsMaxStat(Message.Stat))
	{
		PS->MaxStat(Message.Stat, Message.Value);
	}
	else
	{
		PS->AddStat(Message.Stat, Message.Value);
	}
}

bool UWHRunRecordComponent::IsOpenPassageFloor() const
{
	const AWHGameState* GS = Cast<AWHGameState>(GetOwner());
	const UWHFloorModeData* Mode = GS ? GS->GetCurrentFloorMode() : nullptr;
	return Mode && Mode->Progression == EWHRoomProgressionType::OpenPassages;
}

void UWHRunRecordComponent::HandleRoomCleared(FGameplayTag Channel, const FWHRoomMessageStruct& Message)
{
	// 문 있는 층: 방이 클리어되는 순간 그 방에 살아 있는 플레이어 +1. 화톳불 방은 떠날 때 센다.
	if (IsOpenPassageFloor() || Message.RoomType == EWHRoomType::Bonfire
		|| Message.CompletionResult != EWHRoomCompletionResultType::Success)
	{
		return;
	}

	for (APlayerState* Player : Message.Players)
	{
		if (AWHPlayerState* PS = Cast<AWHPlayerState>(Player))
		{
			PS->AddStat(EWHStatType::RoomsCleared);
		}
	}
}

void UWHRunRecordComponent::HandleRoomEntered(FGameplayTag Channel, const FWHRoomEnteredMessageStruct& Message)
{
	// 뚫린 통로 층: 새 방에 처음 들어가는 순간, 떠나온 방이 아직 안 셌으면 +1 (죽은 방은 안 세게)
	AWHPlayerState* PS = Cast<AWHPlayerState>(Message.Player);
	if (!PS || !Message.Room || !IsOpenPassageFloor())
	{
		return;
	}

	TWeakObjectPtr<AActor>& Current = CurrentRooms.FindOrAdd(PS);
	AActor* Left = Current.Get();
	Current = Message.Room;

	if (!Message.bFirstVisitByPlayer || !Left || Left == Message.Room)
	{
		return;
	}

	const UWHRoomComponent* LeftRoom = Left->FindComponentByClass<UWHRoomComponent>();
	TSet<TWeakObjectPtr<AActor>>& Counted = CountedRooms.FindOrAdd(PS);
	if (LeftRoom && LeftRoom->GetRoomType() != EWHRoomType::Bonfire && !Counted.Contains(Left))
	{
		Counted.Add(Left);
		PS->AddStat(EWHStatType::RoomsCleared);
	}
}

void UWHRunRecordComponent::HandleBonfireDeparted()
{
	const AWHGameState* GS = Cast<AWHGameState>(GetOwner());
	if (!GS)
	{
		return;
	}

	// 투표 출발이든 붕괴든, 그 순간 살아 있는 사람 (화톳불 방에 도착하면 전원 부활하므로 사실상 전원)
	for (APlayerState* Player : GS->PlayerArray)
	{
		AWHPlayerState* PS = Cast<AWHPlayerState>(Player);
		const AWHCharacter* Character = PS ? PS->GetPawn<AWHCharacter>() : nullptr;
		if (Character && !Character->IsDead())
		{
			PS->AddStat(EWHStatType::RoomsCleared);
		}
	}
}

void UWHRunRecordComponent::HandleFloorAdvanced()
{
	const AWHGameState* GS = Cast<AWHGameState>(GetOwner());
	if (!GS || !GS->HasAuthority())
	{
		return;
	}

	if (RunStartSeconds < 0.0)
	{
		RunStartSeconds = GetWorld()->GetTimeSeconds();
		StartPartySize = GS->PlayerArray.Num();
	}

	for (APlayerState* Player : GS->PlayerArray)
	{
		AWHPlayerState* PS = Cast<AWHPlayerState>(Player);
		if (PS && !bResumingFloor)
		{
			PS->AddStat(EWHStatType::FloorsReached);
		}
	}
	bResumingFloor = false;
	FloorModes.Add(GS->GetCurrentFloor(), GS->GetCurrentFloorMode() ? GS->GetCurrentFloorMode()->GetFName() : NAME_None);

	// 층이 바뀌면 이전 층 방은 사라진다
	CurrentRooms.Reset();
	CountedRooms.Reset();

	// 중간 이탈 시 클라가 마지막으로 받은 값으로 저장하므로, 층마다 탐험 시간도 갱신해 둔다
	UpdatePlaySeconds();
}

void UWHRunRecordComponent::UpdatePlaySeconds() const
{
	const AWHGameState* GS = Cast<AWHGameState>(GetOwner());
	if (!GS || RunStartSeconds < 0.0)
	{
		return;
	}

	const int64 Seconds = FMath::FloorToInt64(GetWorld()->GetTimeSeconds() - RunStartSeconds);
	for (APlayerState* Player : GS->PlayerArray)
	{
		if (AWHPlayerState* PS = Cast<AWHPlayerState>(Player))
		{
			PS->SetStat(EWHStatType::PlaySeconds, Seconds);
		}
	}
}

void UWHRunRecordComponent::CaptureFloorMap(int32 Floor)
{
	const AWHGameState* GS = Cast<AWHGameState>(GetOwner());
	TActorIterator<ADungeonGenerator> It(GetWorld());
	const ADungeonGenerator* Generator = It ? *It : nullptr;
	if (!GS || !Generator || Floor < 1 || FloorMaps.ContainsByPredicate([Floor](const FWHFloorMapStruct& Map) { return Map.Floor == Floor; }))
	{
		return;
	}

	FWHFloorMapStruct& Map = FloorMaps.AddDefaulted_GetRef();
	Map.Floor = Floor;
	Map.FloorMode = FloorModes.FindRef(Floor);

	const TArray<ADungeonRoomBase*> Rooms = Generator->GetRooms();
	for (const ADungeonRoomBase* Room : Rooms)
	{
		FWHMapRoomStruct& MapRoom = Map.Rooms.AddDefaulted_GetRef();
		// 방 원점은 입구 가장자리라 가운데로 옮겨서 저장
		const FVector Center = Room->GetActorTransform().TransformPosition(FVector(Room->RoomDimensions.Depth * 0.5f, 0.f, 0.f));
		MapRoom.Location = FVector2D(Center);
		MapRoom.Yaw = Room->GetActorRotation().Yaw;
		MapRoom.Size = FVector2D(Room->RoomDimensions.Depth, Room->RoomDimensions.Width);
		if (const UWHRoomComponent* RoomComponent = Room->FindComponentByClass<UWHRoomComponent>())
		{
			MapRoom.RoomType = RoomComponent->GetRoomType();
			MapRoom.bVisited = RoomComponent->GetRoomState() != EWHRoomStateType::Unvisited;
		}
	}

	for (const FDungeonConnectionStruct& Connection : Generator->GetConnections())
	{
		FWHMapConnectionStruct& MapConnection = Map.Connections.AddDefaulted_GetRef();
		MapConnection.FromRoom = Rooms.IndexOfByKey(Connection.FromRoom.Get());
		MapConnection.ToRoom = Rooms.IndexOfByKey(Connection.ToRoom.Get());
	}
}

void UWHRunRecordComponent::FinishRun(EWHRunOutcomeType Outcome)
{
	AWHGameState* GS = Cast<AWHGameState>(GetOwner());
	if (!GS || !GS->HasAuthority() || bRunFinished)
	{
		return;
	}
	bRunFinished = true;

	UpdatePlaySeconds();
	CaptureFloorMap(GS->GetCurrentFloor());

	FWHRunResultStruct Result;
	Result.Outcome = Outcome == EWHRunOutcomeType::Cleared ? EWHRecordOutcomeType::Cleared : EWHRecordOutcomeType::Wiped;
	Result.FloorReached = GS->GetCurrentFloor();
	Result.Seed = GS->GetRunSeed();
	Result.bCustomSeed = GS->IsCustomSeed();
	Result.PartySize = FMath::Max(1, StartPartySize > 0 ? StartPartySize : GS->PlayerArray.Num());
	Result.FloorMaps = FloorMaps;

	TArray<AWHPlayerState*> Players;
	for (APlayerState* Player : GS->PlayerArray)
	{
		if (AWHPlayerState* PS = Cast<AWHPlayerState>(Player))
		{
			Players.Add(PS);
		}
	}
	Players.Sort([](const AWHPlayerState& A, const AWHPlayerState& B) { return A.GetPartySlot() < B.GetPartySlot(); });

	for (const AWHPlayerState* PS : Players)
	{
		PS->FillRunResult(Result.Party.AddDefaulted_GetRef());
	}

	for (int32 Index = 0; Index < Players.Num(); ++Index)
	{
		AWHPlayerController* PC = Cast<AWHPlayerController>(Players[Index]->GetPlayerController());
		UE_LOG(LogTemp, Log, TEXT("[WHRunRecord] Sending result to %s (%s)"), *Players[Index]->GetPlayerName(), *GetNameSafe(PC));
		if (PC)
		{
			Result.LocalPlayerIndex = Index;
			PC->Client_ReceiveRunResult(Result);
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[WHRunRecord] Run finished: %s, floor %d, %d players, %d floor maps"),
		*UEnum::GetValueAsString(Result.Outcome), Result.FloorReached, Players.Num(), FloorMaps.Num());
}

void UWHRunRecordComponent::SaveRunState(UWHRunSaveGame& SaveGame) const
{
	UpdatePlaySeconds();
	SaveGame.FloorMaps = FloorMaps;
}

void UWHRunRecordComponent::LoadRunState(const UWHRunSaveGame& SaveGame)
{
	FloorMaps = SaveGame.FloorMaps;
	StartPartySize = 1;

	// 저장 때까지 흐른 탐험 시간만큼 앞당겨 시작한 것으로 친다 (저장 뒤 끄기 전까지는 체크포인트라 버려진다)
	const TArray<int64>& Stats = SaveGame.Player.Record.Stats;
	const int32 PlaySecondsIndex = static_cast<int32>(EWHStatType::PlaySeconds);
	const int64 PlaySeconds = Stats.IsValidIndex(PlaySecondsIndex) ? Stats[PlaySecondsIndex] : 0;
	RunStartSeconds = GetWorld()->GetTimeSeconds() - static_cast<double>(PlaySeconds);
	bResumingFloor = true;
}
