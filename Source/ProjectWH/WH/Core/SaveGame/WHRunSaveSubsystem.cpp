#include "WHRunSaveSubsystem.h"
#include "WHRunSaveGame.h"
#include "WH/Core/Loading/WHLoadingSubsystem.h"
#include "Kismet/GameplayStatics.h"

const FString UWHRunSaveSubsystem::SaveSlotName = TEXT("WHRunSuspend");

bool UWHRunSaveSubsystem::HasSuspendedRun() const
{
	return UGameplayStatics::DoesSaveGameExist(SaveSlotName, UserIndex);
}

UWHRunSaveGame* UWHRunSaveSubsystem::LoadSuspendedRun()
{
	if (!HasSuspendedRun())
	{
		return nullptr;
	}

	UWHRunSaveGame* SaveGame = Cast<UWHRunSaveGame>(UGameplayStatics::LoadGameFromSlot(SaveSlotName, UserIndex));
	if (!SaveGame || SaveGame->SaveVersion != UWHRunSaveGame::CurrentVersion || SaveGame->RunMap.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[WHRunSave] Suspended run can't be resumed (version %d, expected %d). Deleting."),
			SaveGame ? SaveGame->SaveVersion : -1, UWHRunSaveGame::CurrentVersion);
		DeleteSuspendedRun();
		return nullptr;
	}
	return SaveGame;
}

void UWHRunSaveSubsystem::SaveSuspendedRun(UWHRunSaveGame* SaveGame)
{
	if (SaveGame && UGameplayStatics::SaveGameToSlot(SaveGame, SaveSlotName, UserIndex))
	{
		UE_LOG(LogTemp, Log, TEXT("[WHRunSave] Saved floor %d %s checkpoint"), SaveGame->Floor, *UEnum::GetValueAsString(SaveGame->Checkpoint));
	}
}

void UWHRunSaveSubsystem::DeleteSuspendedRun()
{
	if (HasSuspendedRun() && UGameplayStatics::DeleteGameInSlot(SaveSlotName, UserIndex))
	{
		UE_LOG(LogTemp, Log, TEXT("[WHRunSave] Deleted suspended run"));
	}
}

bool UWHRunSaveSubsystem::ResumeSuspendedRun()
{
	const UWHRunSaveGame* SaveGame = LoadSuspendedRun();
	UWHLoadingSubsystem* Loading = GetGameInstance()->GetSubsystem<UWHLoadingSubsystem>();
	if (!SaveGame || !Loading)
	{
		return false;
	}

	// AWHGameMode가 ?Resume을 보고 이 저장을 다시 읽는다. 로딩화면이 저장된 영웅을 미리 올리도록 PartyHeroes도 붙인다
	const FString URL = FString::Printf(TEXT("%s?Solo?Resume?PartySize=1?PartyHeroes=%s"),
		*SaveGame->RunMap, *SaveGame->Player.HeroId.PrimaryAssetName.ToString());
	UE_LOG(LogTemp, Log, TEXT("[WHRunSave] Resuming floor %d: %s"), SaveGame->Floor, *URL);
	Loading->ClientTravel(URL, true);
	return true;
}
