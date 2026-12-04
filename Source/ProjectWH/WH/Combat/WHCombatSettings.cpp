#include "WHCombatSettings.h"
#include "Engine/CurveTable.h"
#include "Engine/DataTable.h"
#include "WH/Core/WHSettingsAssetUtils.h"

UDataTable* UWHCombatSettings::GetDamageTable()
{
	if (!LoadedDamageTable)
	{
		LoadedDamageTable = WHKeepSettingsAsset(DamageTable.LoadSynchronous());
	}
	return LoadedDamageTable;
}

UDataTable* UWHCombatSettings::GetMonsterStatTable()
{
	if (!LoadedMonsterStatTable)
	{
		LoadedMonsterStatTable = WHKeepSettingsAsset(MonsterStatTable.LoadSynchronous());
	}
	return LoadedMonsterStatTable;
}

UDataTable* UWHCombatSettings::GetHeroStatTable()
{
	if (!LoadedHeroStatTable)
	{
		LoadedHeroStatTable = WHKeepSettingsAsset(HeroStatTable.LoadSynchronous());
	}
	return LoadedHeroStatTable;
}

UDataTable* UWHCombatSettings::GetMonsterGradeTable()
{
	if (!LoadedMonsterGradeTable)
	{
		LoadedMonsterGradeTable = WHKeepSettingsAsset(MonsterGradeTable.LoadSynchronous());
	}
	return LoadedMonsterGradeTable;
}

float UWHCombatSettings::GetFloorCurveValue(FName RowName, int32 Floor, float Fallback)
{
	if (!LoadedFloorScalingCurves)
	{
		LoadedFloorScalingCurves = WHKeepSettingsAsset(FloorScalingCurves.LoadSynchronous());
	}
	const FRealCurve* Curve = LoadedFloorScalingCurves && !RowName.IsNone()
		? LoadedFloorScalingCurves->FindCurve(RowName, TEXT("WHCombatSettings"), false)
		: nullptr;
	return Curve ? Curve->Eval(static_cast<float>(FMath::Max(1, Floor))) : Fallback;
}
