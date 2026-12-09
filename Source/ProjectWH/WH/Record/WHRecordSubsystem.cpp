#include "WHRecordSubsystem.h"
#include "WHRecordSaveGame.h"
#include "WHRecordSettings.h"
#include "WH/Core/WHGameState.h"
#include "WH/Core/WHPlayerState.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"
#include "WH/Monster/WHMonsterDefinitionRowStruct.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	/** 한 판 저스트 회피 성공률 최고치 (천분율). 통계 종류가 아니라 판 끝에 계산해 최고 기록에만 둔다 */
	const FName BestPerfectDodgeRateKey(TEXT("PerfectDodgeRate"));

	int64 StatAt(const TArray<int64>& Stats, EWHStatType Type)
	{
		return Stats.IsValidIndex(static_cast<int32>(Type)) ? Stats[static_cast<int32>(Type)] : 0;
	}

	const UDataTable* LoadTable(const TSoftObjectPtr<UDataTable>& Table)
	{
		return Table.IsNull() ? nullptr : Table.LoadSynchronous();
	}
}

UWHRecordSubsystem* UWHRecordSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UWHRecordSubsystem>() : nullptr;
}

bool UWHRecordSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	// 기록은 각자 PC에만 — 데디서버(에디터 PIE 서버 포함)는 만들지 않는다
	const UGameInstance* GameInstance = Cast<UGameInstance>(Outer);
	return GameInstance && !GameInstance->IsDedicatedServerInstance() && Super::ShouldCreateSubsystem(Outer);
}

void UWHRecordSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (UGameplayStatics::DoesSaveGameExist(GetSlotName(), 0))
	{
		SaveGame = Cast<UWHRecordSaveGame>(UGameplayStatics::LoadGameFromSlot(GetSlotName(), 0));
	}
	if (!SaveGame)
	{
		SaveGame = Cast<UWHRecordSaveGame>(UGameplayStatics::CreateSaveGameObject(UWHRecordSaveGame::StaticClass()));
	}

	// 지난 실행이 판 도중에 꺼졌으면(크래시) 그때 임시 저장한 값으로 "이탈" 판 마무리
	if (SaveGame->bRunInProgress)
	{
		UE_LOG(LogTemp, Log, TEXT("[WHRecord] Finishing a run interrupted last session (seed %d, floor %d)"),
			SaveGame->InProgressRun.Seed, SaveGame->InProgressRun.FloorReached);
		FWHRunResultStruct Interrupted = SaveGame->InProgressRun;
		Interrupted.Outcome = EWHRecordOutcomeType::Abandoned;
		CommitRun(Interrupted);
	}

	PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UWHRecordSubsystem::HandlePostLoadMap);
}

void UWHRecordSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);

	// 판 도중에 게임을 끔
	CommitAbandonedRun();

	Super::Deinitialize();
}

FString UWHRecordSubsystem::GetSlotName() const
{
	// PIE는 한 프로세스에 클라가 여럿이라 창마다 슬롯을 나눈다
	const FWorldContext* Context = GetGameInstance() ? GetGameInstance()->GetWorldContext() : nullptr;
	return Context && Context->PIEInstance > 0
		? FString::Printf(TEXT("WHRecords_PIE%d"), Context->PIEInstance)
		: FString(TEXT("WHRecords"));
}

void UWHRecordSubsystem::Save()
{
	if (SaveGame)
	{
		UGameplayStatics::SaveGameToSlot(SaveGame, GetSlotName(), 0);
	}
}

void UWHRecordSubsystem::UpdateRunInProgress(const AWHPlayerState* PlayerState)
{
	// 결과를 받은 뒤에도 복제는 계속 온다 — 같은 판을 "진행 중"으로 되살리지 않는다
	const AWHGameState* GS = PlayerState ? PlayerState->GetWorld()->GetGameState<AWHGameState>() : nullptr;
	if (!GS || !SaveGame || bResultReceivedThisMap)
	{
		return;
	}

	bRunInProgress = true;
	RunInProgress.Outcome = EWHRecordOutcomeType::Abandoned;
	RunInProgress.FloorReached = GS->GetCurrentFloor();
	RunInProgress.Seed = GS->GetRunSeed();
	RunInProgress.bCustomSeed = GS->IsCustomSeed();
	RunInProgress.PartySize = FMath::Max(RunInProgress.PartySize, GS->PlayerArray.Num());
	RunInProgress.LocalPlayerIndex = 0;
	RunInProgress.Party.SetNum(1);

	FWHPlayerRunResultStruct& Local = RunInProgress.Party[0];
	Local.PlayerName = PlayerState->GetPlayerName();
	Local.Element = PlayerState->GetStartingElement();
	Local.Stats = PlayerState->GetRunStats();
	Local.AppliedAugments = PlayerState->GetPickedAugmentHistory();

	// 크래시 대비: 층이 바뀔 때마다 디스크에도
	if (TempSavedFloor != RunInProgress.FloorReached)
	{
		TempSavedFloor = RunInProgress.FloorReached;
		SaveGame->bRunInProgress = true;
		SaveGame->InProgressRun = RunInProgress;
		Save();
	}
}

void UWHRecordSubsystem::HandlePostLoadMap(UWorld* LoadedWorld)
{
	// PIE에선 다른 창의 맵 로딩도 들어온다
	if (LoadedWorld && LoadedWorld->GetGameInstance() == GetGameInstance())
	{
		CommitAbandonedRun();
		bResultReceivedThisMap = false;
	}
}

void UWHRecordSubsystem::CommitAbandonedRun()
{
	if (!bRunInProgress)
	{
		return;
	}
	UE_LOG(LogTemp, Log, TEXT("[WHRecord] Left the run before the result (seed %d, floor %d). Saving as abandoned."),
		RunInProgress.Seed, RunInProgress.FloorReached);
	// CommitRun이 진행 중 값을 비우므로 복사해서 넘긴다
	const FWHRunResultStruct Abandoned = RunInProgress;
	CommitRun(Abandoned);
}

void UWHRecordSubsystem::RecordAbandonedRun(const FWHRunResultStruct& Result)
{
	FWHRunResultStruct Abandoned = Result;
	Abandoned.Outcome = EWHRecordOutcomeType::Abandoned;
	CommitRun(Abandoned);
}

void UWHRecordSubsystem::HandleRunResult(const FWHRunResultStruct& Result)
{
	LastResult = CommitRun(Result);
	bHasLastResult = true;
	bResultReceivedThisMap = true;

	FWHRecordResultReadyMessageStruct Message;
	Message.View = LastResult;
	WHMessageTags::Broadcast(GetGameInstance()->GetWorld(), WHMessageTags::Record_ResultReady, Message);
}

FWHRunResultViewStruct UWHRecordSubsystem::CommitRun(const FWHRunResultStruct& Result)
{
	bRunInProgress = false;
	RunInProgress = FWHRunResultStruct();
	TempSavedFloor = 0;

	FWHRunResultViewStruct View;
	View.Result = Result;
	View.bRecorded = !Result.bCustomSeed;

	const FWHPlayerRunResultStruct* Local = Result.Party.IsValidIndex(Result.LocalPlayerIndex) ? &Result.Party[Result.LocalPlayerIndex] : nullptr;

	// 시드 이력은 직접 입력한 판도 남긴다
	FWHRunRecordStruct Record;
	Record.Seed = Result.Seed;
	Record.Date = FDateTime::Now();
	Record.Outcome = Result.Outcome;
	Record.PartySize = Result.PartySize;
	Record.Element = Local ? Local->Element : NAME_None;
	Record.FloorReached = Result.FloorReached;
	Record.PlaySeconds = Local ? StatAt(Local->Stats, EWHStatType::PlaySeconds) : 0;
	Record.bCustomSeed = Result.bCustomSeed;
	Record.FloorMaps = Result.FloorMaps;
	SaveGame->RecentRuns.Insert(Record, 0);
	SaveGame->RecentRuns.SetNum(FMath::Min(SaveGame->RecentRuns.Num(), GetDefault<UWHRecordSettings>()->RecentRunCount));

	if (View.bRecorded && Local)
	{
		ApplyStats(Result, *Local, View);
		ApplyCollections(*Local, View);
		ApplyAchievements(Result, *Local, View);
	}

	SaveGame->bRunInProgress = false;
	SaveGame->InProgressRun = FWHRunResultStruct();
	Save();

	UE_LOG(LogTemp, Log, TEXT("[WHRecord] Run saved: %s, floor %d, recorded=%d, new records %d, unlocked %d"),
		*UEnum::GetValueAsString(Result.Outcome), Result.FloorReached, View.bRecorded, View.NewRecords.Num(), View.Unlocked.Num());
	return View;
}

void UWHRecordSubsystem::ApplyStats(const FWHRunResultStruct& Result, const FWHPlayerRunResultStruct& Local, FWHRunResultViewStruct& View)
{
	for (int32 Index = 0; Index < WHStats::Num; ++Index)
	{
		const EWHStatType Type = static_cast<EWHStatType>(Index);
		if (WHStats::IsRunCountStat(Type))
		{
			continue;
		}

		const FName Key = WHStats::ToName(Type);
		const int64 Value = StatAt(Local.Stats, Type);
		if (!WHStats::IsMaxStat(Type))
		{
			SaveGame->Totals.FindOrAdd(Key) += Value;
		}
		if (WHStats::TracksBestInRun(Type) && Value > 0)
		{
			int64& Best = SaveGame->BestInRun.FindOrAdd(Key);
			if (Value > Best)
			{
				Best = Value;
				View.NewRecords.Add(Type);
			}
		}
	}

	const int64 Dodges = StatAt(Local.Stats, EWHStatType::DodgesUsed);
	if (Dodges > 0)
	{
		int64& BestRate = SaveGame->BestInRun.FindOrAdd(BestPerfectDodgeRateKey);
		BestRate = FMath::Max(BestRate, StatAt(Local.Stats, EWHStatType::PerfectDodges) * 1000 / Dodges);
	}

	// 판 단위
	const bool bCleared = Result.Outcome == EWHRecordOutcomeType::Cleared;
	auto AddTotal = [this](EWHStatType Type) { SaveGame->Totals.FindOrAdd(WHStats::ToName(Type)) += 1; };
	AddTotal(EWHStatType::RunsPlayed);
	if (bCleared)
	{
		AddTotal(EWHStatType::RunsCleared);
	}
	static const EWHStatType PlayedBySize[] = { EWHStatType::RunsPlayedSolo, EWHStatType::RunsPlayedDuo, EWHStatType::RunsPlayedTrio };
	static const EWHStatType ClearedBySize[] = { EWHStatType::RunsClearedSolo, EWHStatType::RunsClearedDuo, EWHStatType::RunsClearedTrio };
	const int32 SizeIndex = FMath::Clamp(Result.PartySize, 1, 3) - 1;
	AddTotal(PlayedBySize[SizeIndex]);
	if (bCleared)
	{
		AddTotal(ClearedBySize[SizeIndex]);
	}

	const int64 PlaySeconds = StatAt(Local.Stats, EWHStatType::PlaySeconds);
	if (bCleared && PlaySeconds > 0 && (SaveGame->FastestClearSeconds == 0 || PlaySeconds < SaveGame->FastestClearSeconds))
	{
		SaveGame->FastestClearSeconds = PlaySeconds;
	}

	if (!Local.Element.IsNone())
	{
		SaveGame->ElementPlays.FindOrAdd(Local.Element) += 1;
		if (bCleared)
		{
			SaveGame->ElementClears.FindOrAdd(Local.Element) += 1;
		}
	}

	for (const FName& NodeId : Local.ChosenAugments)
	{
		SaveGame->AugmentPickCounts.FindOrAdd(NodeId) += 1;
	}
	if (SaveGame->MostKilledBy.IsNone())
	{
		// 이 값이 생기기 전 저장: 지금까지의 최다로 시작
		int32 Count;
		GetMostKilledBy(SaveGame->MostKilledBy, Count);
	}
	for (const FGameplayTag& Cause : Local.DeathCauses)
	{
		if (Cause.IsValid())
		{
			// 죽은 순서대로 → 횟수가 같으면 나중 것(가장 최근)으로 바뀐다
			const int32 Count = ++SaveGame->KilledByCounts.FindOrAdd(Cause.GetTagName());
			if (Count >= SaveGame->KilledByCounts.FindRef(SaveGame->MostKilledBy))
			{
				SaveGame->MostKilledBy = Cause.GetTagName();
			}
		}
	}
}

void UWHRecordSubsystem::ApplyCollections(const FWHPlayerRunResultStruct& Local, FWHRunResultViewStruct& View)
{
	for (const FWHItemCountStruct& Item : Local.AcquiredItems)
	{
		EWHCollectionType Type;
		if (FindItemCollectionType(Item.ItemId, Type) && Unlock(Type, Item.ItemId, Item.Count, View))
		{
			View.NewItems.Add(Item.ItemId);
		}
	}

	for (const FName& NodeId : Local.AppliedAugments)
	{
		Unlock(EWHCollectionType::Augment, NodeId, 1, View);
	}

	for (const FWHTagCountStruct& Kill : Local.MonsterKills)
	{
		if (Kill.Tag.IsValid())
		{
			Unlock(EWHCollectionType::Monster, Kill.Tag.GetTagName(), Kill.Count, View);
		}
	}
}

void UWHRecordSubsystem::ApplyAchievements(const FWHRunResultStruct& Result, const FWHPlayerRunResultStruct& Local, FWHRunResultViewStruct& View)
{
	const UDataTable* Table = LoadTable(GetDefault<UWHRecordSettings>()->AchievementTable);
	if (!Table)
	{
		return;
	}

	Table->ForeachRow<FWHAchievementRowStruct>(TEXT("WHRecord"), [&](const FName& RowName, const FWHAchievementRowStruct& Row)
	{
		if (Row.Conditions.Num() == 0 || GetCollectionEntry(EWHCollectionType::Achievement, RowName).bUnlocked)
		{
			return;
		}
		for (const FWHAchievementConditionStruct& Condition : Row.Conditions)
		{
			if (!IsConditionMet(Condition, Result, Local))
			{
				return;
			}
		}
		Unlock(EWHCollectionType::Achievement, RowName, 1, View);
		UE_LOG(LogTemp, Log, TEXT("[WHRecord] Achievement unlocked: %s"), *RowName.ToString());
	});
}

bool UWHRecordSubsystem::IsConditionMet(const FWHAchievementConditionStruct& Condition, const FWHRunResultStruct& Result, const FWHPlayerRunResultStruct& Local) const
{
	switch (Condition.Type)
	{
	case EWHAchievementConditionType::TotalStat:
		return GetTotalStat(Condition.Stat) >= Condition.Threshold;

	case EWHAchievementConditionType::RunStat:
		return StatAt(Local.Stats, Condition.Stat) >= Condition.Threshold;

	case EWHAchievementConditionType::RunStatRatio:
	{
		const int64 Denominator = StatAt(Local.Stats, Condition.DenominatorStat);
		return Denominator > 0 && Denominator >= Condition.MinDenominator
			&& static_cast<double>(StatAt(Local.Stats, Condition.Stat)) / Denominator >= Condition.Threshold;
	}

	case EWHAchievementConditionType::RunCleared:
		return Result.Outcome == EWHRecordOutcomeType::Cleared;

	case EWHAchievementConditionType::CollectionRatio:
	{
		int32 Unlocked = 0;
		int32 Total = 0;
		GetCollectionProgress(Condition.CollectionType, Unlocked, Total);
		return Total > 0 && static_cast<double>(Unlocked) / Total >= Condition.Threshold;
	}
	}
	return false;
}

bool UWHRecordSubsystem::Unlock(EWHCollectionType Type, FName Id, int32 Count, FWHRunResultViewStruct& View)
{
	if (Id.IsNone())
	{
		return false;
	}

	FWHCollectionEntryStruct& Entry = SaveGame->Collection.FindOrAdd(MakeCollectionKey(Type, Id));
	Entry.Count += Count;
	if (Entry.bUnlocked)
	{
		return false;
	}

	Entry.bUnlocked = true;
	Entry.FirstUnlocked = FDateTime::Now();
	View.Unlocked.Add({ Type, Id });
	return true;
}

FName UWHRecordSubsystem::MakeCollectionKey(EWHCollectionType Type, FName Id)
{
	static const UEnum* Enum = StaticEnum<EWHCollectionType>();
	return FName(*FString::Printf(TEXT("%s.%s"), *Enum->GetNameStringByValue(static_cast<int64>(Type)), *Id.ToString()));
}

bool UWHRecordSubsystem::FindItemCollectionType(FName ItemId, EWHCollectionType& OutType) const
{
	const UDataTable* Table = LoadTable(GetDefault<UWHRecordSettings>()->ItemTable);
	const FWHItemDefinitionRowStruct* Row = Table ? Table->FindRow<FWHItemDefinitionRowStruct>(ItemId, TEXT("WHRecord"), false) : nullptr;
	switch (Row ? Row->Category : EWHItemCategoryType::None)
	{
	case EWHItemCategoryType::Relic:      OutType = EWHCollectionType::Relic; return true;
	case EWHItemCategoryType::Equipment:  OutType = EWHCollectionType::Equipment; return true;
	case EWHItemCategoryType::Consumable: OutType = EWHCollectionType::Consumable; return true;
	default: return false;
	}
}

bool UWHRecordSubsystem::GetLastResult(FWHRunResultViewStruct& OutView) const
{
	OutView = LastResult;
	return bHasLastResult;
}

int64 UWHRecordSubsystem::GetRunStat(const FWHPlayerRunResultStruct& Player, EWHStatType Type)
{
	return StatAt(Player.Stats, Type);
}

int64 UWHRecordSubsystem::GetTotalStat(EWHStatType Type) const
{
	return SaveGame ? SaveGame->Totals.FindRef(WHStats::ToName(Type)) : 0;
}

int64 UWHRecordSubsystem::GetBestStat(EWHStatType Type) const
{
	return SaveGame ? SaveGame->BestInRun.FindRef(WHStats::ToName(Type)) : 0;
}

float UWHRecordSubsystem::GetBestPerfectDodgeRate() const
{
	return SaveGame ? SaveGame->BestInRun.FindRef(BestPerfectDodgeRateKey) / 1000.f : 0.f;
}

float UWHRecordSubsystem::GetWinRate() const
{
	const int64 Played = GetTotalStat(EWHStatType::RunsPlayed);
	return Played > 0 ? static_cast<float>(GetTotalStat(EWHStatType::RunsCleared)) / Played : 0.f;
}

int64 UWHRecordSubsystem::GetFastestClearSeconds() const
{
	return SaveGame ? SaveGame->FastestClearSeconds : 0;
}

void UWHRecordSubsystem::GetElementRecord(FName Element, int32& OutPlays, int32& OutClears) const
{
	OutPlays = SaveGame ? SaveGame->ElementPlays.FindRef(Element) : 0;
	OutClears = SaveGame ? SaveGame->ElementClears.FindRef(Element) : 0;
}

bool UWHRecordSubsystem::GetMostPickedAugment(FName& OutNodeId, int32& OutCount) const
{
	OutNodeId = NAME_None;
	OutCount = 0;
	if (SaveGame)
	{
		for (const TPair<FName, int32>& Pick : SaveGame->AugmentPickCounts)
		{
			if (Pick.Value > OutCount)
			{
				OutNodeId = Pick.Key;
				OutCount = Pick.Value;
			}
		}
	}
	return OutCount > 0;
}

bool UWHRecordSubsystem::GetMostKilledBy(FName& OutSpecies, int32& OutCount) const
{
	OutSpecies = NAME_None;
	OutCount = 0;
	if (SaveGame && SaveGame->KilledByCounts.Contains(SaveGame->MostKilledBy))
	{
		OutSpecies = SaveGame->MostKilledBy;
		OutCount = SaveGame->KilledByCounts[OutSpecies];
	}
	else if (SaveGame)
	{
		for (const TPair<FName, int32>& Killer : SaveGame->KilledByCounts)
		{
			if (Killer.Value > OutCount)
			{
				OutSpecies = Killer.Key;
				OutCount = Killer.Value;
			}
		}
	}
	return OutCount > 0;
}

int32 UWHRecordSubsystem::GetKilledByCount(FName Species) const
{
	return SaveGame ? SaveGame->KilledByCounts.FindRef(Species) : 0;
}

bool UWHRecordSubsystem::GetAchievementProgress(const FWHAchievementRowStruct& Row, int64& OutCurrent, int64& OutTarget, EWHAchievementConditionType& OutType) const
{
	// 숫자로 셀 수 있는 첫 조건 (누적 / 한 판 최고 / 도감 수)
	for (const FWHAchievementConditionStruct& Condition : Row.Conditions)
	{
		OutType = Condition.Type;
		switch (Condition.Type)
		{
		case EWHAchievementConditionType::TotalStat:
			OutCurrent = GetTotalStat(Condition.Stat);
			OutTarget = FMath::CeilToInt64(Condition.Threshold);
			return OutTarget > 0;

		case EWHAchievementConditionType::RunStat:
			OutCurrent = GetBestStat(Condition.Stat);
			OutTarget = FMath::CeilToInt64(Condition.Threshold);
			return OutTarget > 0;

		case EWHAchievementConditionType::CollectionRatio:
		{
			int32 Unlocked = 0;
			int32 Total = 0;
			GetCollectionProgress(Condition.CollectionType, Unlocked, Total);
			OutCurrent = Unlocked;
			OutTarget = FMath::CeilToInt64(Condition.Threshold * Total);
			return OutTarget > 0;
		}

		default:
			break;
		}
	}
	return false;
}

TArray<FName> UWHRecordSubsystem::GetCollectionIds(EWHCollectionType Type) const
{
	TArray<FName> Ids;
	const UWHRecordSettings* Settings = GetDefault<UWHRecordSettings>();

	switch (Type)
	{
	case EWHCollectionType::Relic:
	case EWHCollectionType::Equipment:
	case EWHCollectionType::Consumable:
		if (const UDataTable* Table = LoadTable(Settings->ItemTable))
		{
			Table->ForeachRow<FWHItemDefinitionRowStruct>(TEXT("WHRecord"), [&](const FName& RowName, const FWHItemDefinitionRowStruct& Row)
			{
				EWHCollectionType RowType;
				if (FindItemCollectionType(RowName, RowType) && RowType == Type)
				{
					Ids.Add(RowName);
				}
			});
		}
		break;

	case EWHCollectionType::Augment:
		for (const TSoftObjectPtr<UDataTable>& AugmentTable : Settings->AugmentTables)
		{
			if (const UDataTable* Table = LoadTable(AugmentTable))
			{
				for (const FName& RowName : Table->GetRowNames())
				{
					if (!Settings->HiddenAugments.Contains(RowName))
					{
						Ids.Add(RowName);
					}
				}
			}
		}
		break;

	case EWHCollectionType::Monster:
		if (const UDataTable* Table = LoadTable(Settings->MonsterTable))
		{
			Table->ForeachRow<FWHMonsterDefinitionRowStruct>(TEXT("WHRecord"), [&](const FName& RowName, const FWHMonsterDefinitionRowStruct& Row)
			{
				if (Row.SpeciesTag.IsValid())
				{
					Ids.Add(Row.SpeciesTag.GetTagName());
				}
			});
		}
		break;

	case EWHCollectionType::Achievement:
		if (const UDataTable* Table = LoadTable(Settings->AchievementTable))
		{
			Ids = Table->GetRowNames();
		}
		break;
	}
	return Ids;
}

FWHCollectionEntryStruct UWHRecordSubsystem::GetCollectionEntry(EWHCollectionType Type, FName Id) const
{
	return SaveGame ? SaveGame->Collection.FindRef(MakeCollectionKey(Type, Id)) : FWHCollectionEntryStruct();
}

void UWHRecordSubsystem::GetCollectionProgress(EWHCollectionType Type, int32& OutUnlocked, int32& OutTotal) const
{
	const TArray<FName> Ids = GetCollectionIds(Type);
	OutTotal = Ids.Num();
	OutUnlocked = 0;
	for (const FName& Id : Ids)
	{
		OutUnlocked += GetCollectionEntry(Type, Id).bUnlocked ? 1 : 0;
	}
}

void UWHRecordSubsystem::MarkCollectionSeen(EWHCollectionType Type)
{
	if (!SaveGame)
	{
		return;
	}

	bool bChanged = false;
	for (const FName& Id : GetCollectionIds(Type))
	{
		FWHCollectionEntryStruct* Entry = SaveGame->Collection.Find(MakeCollectionKey(Type, Id));
		if (Entry && Entry->bUnlocked && !Entry->bSeen)
		{
			Entry->bSeen = true;
			bChanged = true;
		}
	}
	if (bChanged)
	{
		Save();
	}
}

const TArray<FWHRunRecordStruct>& UWHRecordSubsystem::GetRecentRuns() const
{
	static const TArray<FWHRunRecordStruct> Empty;
	return SaveGame ? SaveGame->RecentRuns : Empty;
}
