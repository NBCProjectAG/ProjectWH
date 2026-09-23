#include "WHLocalProgressSaveGame.h"
#include "Kismet/GameplayStatics.h"

const FString UWHLocalProgressSaveGame::SaveSlotName = TEXT("WHLocalProgress");
const int32 UWHLocalProgressSaveGame::UserIndex = 0;

UWHLocalProgressSaveGame* UWHLocalProgressSaveGame::LoadOrCreate()
{
	if (UGameplayStatics::DoesSaveGameExist(SaveSlotName, UserIndex))
	{
		if (USaveGame* Loaded = UGameplayStatics::LoadGameFromSlot(SaveSlotName, UserIndex))
		{
			if (UWHLocalProgressSaveGame* TypedSave = Cast<UWHLocalProgressSaveGame>(Loaded))
			{
				return TypedSave;
			}
		}
	}

	return Cast<UWHLocalProgressSaveGame>(UGameplayStatics::CreateSaveGameObject(UWHLocalProgressSaveGame::StaticClass()));
}

void UWHLocalProgressSaveGame::SaveProgress()
{
	UGameplayStatics::SaveGameToSlot(this, SaveSlotName, UserIndex);
}
