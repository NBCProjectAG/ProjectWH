#include "WHGameState.h"
#include "Flow/WHRunStateManagerComponent.h"
#include "WH/Record/WHRunRecordComponent.h"
#include "WH/PCG/WHFloorMapComponent.h"
#include "WH/PCG/WHFloorModeData.h"
#include "SaveGame/WHRunSaveGame.h"
#include "Net/UnrealNetwork.h"
#include "Engine/GameInstance.h"
#include "WH/Audio/WHMusicSubsystem.h"

AWHGameState::AWHGameState()
{
	RunStateManagerComponent = CreateDefaultSubobject<UWHRunStateManagerComponent>(TEXT("RunStateManagerComponent"));
	RunRecordComponent = CreateDefaultSubobject<UWHRunRecordComponent>(TEXT("RunRecordComponent"));
	FloorMapComponent = CreateDefaultSubobject<UWHFloorMapComponent>(TEXT("FloorMapComponent"));
}

void AWHGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWHGameState, CurrentFloor);
	DOREPLIFETIME(AWHGameState, CurrentFloorMode);
	DOREPLIFETIME(AWHGameState, RunSeed);
	DOREPLIFETIME(AWHGameState, bCustomSeed);
	DOREPLIFETIME(AWHGameState, MusicSet);
	DOREPLIFETIME(AWHGameState, MusicState);
}

void AWHGameState::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// 입력이 없으면 무작위 시드. 로비가 ?Seed=N을 넘기면 첫 층 전에 ApplyCustomSeed로 덮는다.
	// 다른 액터의 BeginPlay보다 먼저 정해지도록 여기서.
	if (HasAuthority())
	{
		RunSeed = FMath::Rand32();
	}
}

void AWHGameState::ApplyCustomSeed(int32 Seed)
{
	if (!HasAuthority() || CurrentFloor > 0 || Seed < 0)
	{
		return;
	}

	RunSeed = Seed;
	bCustomSeed = true;
	UE_LOG(LogTemp, Log, TEXT("[WHGameState] Custom seed %d"), RunSeed);
}

FRandomStream AWHGameState::MakeRunStream(const TCHAR* Domain, int32 A, int32 B) const
{
	// FName 해시는 프로세스마다 달라서 문자열 CRC를 쓴다 — 같은 시드면 다른 서버/다른 날에도 같아야 한다
	uint32 Hash = HashCombine(GetTypeHash(RunSeed), FCrc::StrCrc32(Domain));
	Hash = HashCombine(Hash, GetTypeHash(A));
	Hash = HashCombine(Hash, GetTypeHash(B));
	return FRandomStream(static_cast<int32>(Hash));
}

int32 AWHGameState::GetDungeonSeed(int32 Floor) const
{
	// ADungeonGenerator는 -1을 "무작위"로 쓰므로 음수가 안 나오게
	return static_cast<int32>(MakeRunStream(TEXT("Dungeon"), Floor).GetUnsignedInt() & 0x7fffffff);
}

int32 AWHGameState::ClaimContentIndex(FName ContentType)
{
	return ContentIndices.FindOrAdd(ContentType)++;
}

void AWHGameState::SaveRunState(UWHRunSaveGame& SaveGame) const
{
	SaveGame.RunSeed = RunSeed;
	SaveGame.bCustomSeed = bCustomSeed;
	SaveGame.Floor = CurrentFloor;
	SaveGame.ContentIndices = FloorStartContentIndices;
	RunRecordComponent->SaveRunState(SaveGame);
}

void AWHGameState::LoadRunState(const UWHRunSaveGame& SaveGame)
{
	if (!HasAuthority() || CurrentFloor > 0)
	{
		return;
	}

	RunSeed = SaveGame.RunSeed;
	bCustomSeed = SaveGame.bCustomSeed;
	CurrentFloor = FMath::Max(SaveGame.Floor - 1, 0);
	ContentIndices = SaveGame.ContentIndices;
	RunRecordComponent->LoadRunState(SaveGame);
	UE_LOG(LogTemp, Log, TEXT("[WHGameState] Resuming run seed %d at floor %d"), RunSeed, SaveGame.Floor);
}

int32 AWHGameState::AdvanceFloor(const TArray<TObjectPtr<UWHFloorModeData>>& ModeCandidates)
{
	if (!HasAuthority())
	{
		return INDEX_NONE;
	}

	if (CurrentFloor == 0)
	{
		UE_LOG(LogTemp, Log, TEXT("[WHGameState] Run seed %d%s"), RunSeed, bCustomSeed ? TEXT(" (custom)") : TEXT(""));
	}

	++CurrentFloor;
	FloorStartContentIndices = ContentIndices;

	const FRandomStream ModeStream = MakeRunStream(TEXT("FloorMode"), CurrentFloor);
	const int32 SelectedIndex = ModeCandidates.IsEmpty() ? INDEX_NONE : ModeStream.RandRange(0, ModeCandidates.Num() - 1);
	CurrentFloorMode = SelectedIndex != INDEX_NONE ? ModeCandidates[SelectedIndex].Get() : nullptr;

	UE_LOG(LogTemp, Log, TEXT("[WHGameState] Floor %d (%s)"), CurrentFloor, *GetNameSafe(CurrentFloorMode));

	RunRecordComponent->HandleFloorAdvanced();
	return SelectedIndex;
}

void AWHGameState::SetMusicSet(UWHMusicSetData* InMusicSet)
{
	if (!HasAuthority() || (MusicSet == InMusicSet && MusicState == EWHMusicStateType::Explore))
	{
		return;
	}
	MusicSet = InMusicSet;
	MusicState = EWHMusicStateType::Explore;
	OnRep_Music();
}

void AWHGameState::SetMusicState(EWHMusicStateType InMusicState)
{
	if (!HasAuthority() || MusicState == InMusicState)
	{
		return;
	}
	MusicState = InMusicState;
	OnRep_Music();
}

void AWHGameState::OnRep_Music()
{
	// 데디 서버에는 이 서브시스템이 없다
	if (UWHMusicSubsystem* Music = GetGameInstance() ? GetGameInstance()->GetSubsystem<UWHMusicSubsystem>() : nullptr)
	{
		Music->Refresh();
	}
}
