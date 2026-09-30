#include "WHRecordSettings.h"
#include "Engine/DataTable.h"

UWHRecordSettings::UWHRecordSettings()
{
	ItemTable = TSoftObjectPtr<UDataTable>(FSoftObjectPath(TEXT("/Game/WH/Item/Data/DataTable/DT_WHAllItems.DT_WHAllItems")));
	AugmentTables.Add(TSoftObjectPtr<UDataTable>(FSoftObjectPath(TEXT("/Game/WH/AbilitySystem/Augment/BattleMage/DT_WHAugmentNodes_BattleMage.DT_WHAugmentNodes_BattleMage"))));
	MonsterTable = TSoftObjectPtr<UDataTable>(FSoftObjectPath(TEXT("/Game/WH/Monster/Data/DT_WHMonsters.DT_WHMonsters")));
	AchievementTable = TSoftObjectPtr<UDataTable>(FSoftObjectPath(TEXT("/Game/WH/Core/Record/DT_WHAchievements.DT_WHAchievements")));
}
