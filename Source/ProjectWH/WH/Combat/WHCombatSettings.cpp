#include "WHCombatSettings.h"
#include "Engine/CurveTable.h"
#include "Engine/DataTable.h"

UDataTable* UWHCombatSettings::GetDamageTable()
{
	if (!LoadedDamageTable)
	{
		LoadedDamageTable = DamageTable.LoadSynchronous();
	}
	return LoadedDamageTable;
}

UDataTable* UWHCombatSettings::GetMonsterStatTable()
{
	if (!LoadedMonsterStatTable)
	{
		LoadedMonsterStatTable = MonsterStatTable.LoadSynchronous();
	}
	return LoadedMonsterStatTable;
}

UDataTable* UWHCombatSettings::GetHeroStatTable()
{
	if (!LoadedHeroStatTable)
	{
		LoadedHeroStatTable = HeroStatTable.LoadSynchronous();
	}
	return LoadedHeroStatTable;
}

UDataTable* UWHCombatSettings::GetMonsterGradeTable()
{
	if (!LoadedMonsterGradeTable)
	{
		LoadedMonsterGradeTable = MonsterGradeTable.LoadSynchronous();
	}
	return LoadedMonsterGradeTable;
}

float UWHCombatSettings::GetFloorCurveValue(FName RowName, int32 Floor, float Fallback)
{
	if (!LoadedFloorScalingCurves)
	{
		LoadedFloorScalingCurves = FloorScalingCurves.LoadSynchronous();
	}
	const FRealCurve* Curve = LoadedFloorScalingCurves && !RowName.IsNone()
		? LoadedFloorScalingCurves->FindCurve(RowName, TEXT("WHCombatSettings"), false)
		: nullptr;
	return Curve ? Curve->Eval(static_cast<float>(FMath::Max(1, Floor))) : Fallback;
}
