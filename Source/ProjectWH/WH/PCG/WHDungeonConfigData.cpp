#include "WHDungeonConfigData.h"
#include "WHDungeonSettings.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "UObject/AssetRegistryTagsContext.h"
#include "WHFloorModeData.h"
#include "Rooms/DungeonRoomBase.h"

const FName UWHDungeonConfigData::FirstRegionNameTag(TEXT("FirstRegionName"));
const FName UWHDungeonConfigData::FirstRegionLoreTag(TEXT("FirstRegionLore"));

void UWHDungeonConfigData::GetAssetRegistryTags(FAssetRegistryTagsContext Context) const
{
	Super::GetAssetRegistryTags(Context);

	const FText Name = Regions.IsEmpty() ? FText::GetEmpty() : Regions[0].RegionName;
	const FText Lore = GetFloorLore(1);
	FString NameValue;
	FString LoreValue;
	FTextStringHelper::WriteToBuffer(NameValue, Name);
	FTextStringHelper::WriteToBuffer(LoreValue, Lore);
	Context.AddTag(FAssetRegistryTag(FirstRegionNameTag, NameValue, FAssetRegistryTag::TT_Hidden));
	Context.AddTag(FAssetRegistryTag(FirstRegionLoreTag, LoreValue, FAssetRegistryTag::TT_Hidden));
}

namespace
{
	bool IsRegionFinalFloor(int32 Floor)
	{
		return Floor % UWHDungeonConfigData::FloorsPerRegion == 0;
	}

	/** 층이 속한 지역의 그 층 후보 목록 (지역 첫 층 / 마지막 층) */
	const TArray<FWHFloorModeEntry>* GetFloorEntries(const FWHRegionConfig* Region, int32 Floor)
	{
		if (!Region)
		{
			return nullptr;
		}
		return IsRegionFinalFloor(Floor) ? &Region->RegionFinalFloor : &Region->RegionFirstFloor;
	}
}

FText UWHDungeonConfigData::GetFloorLore(int32 Floor) const
{
	const FWHRegionConfig* Region = GetRegionForFloor(Floor);
	if (!Region)
	{
		return FText::GetEmpty();
	}
	return IsRegionFinalFloor(Floor) ? Region->FinalFloorLore : Region->FirstFloorLore;
}

const FWHRegionConfig* UWHDungeonConfigData::GetRegionForFloor(int32 Floor) const
{
	if (Floor < 1)
	{
		return nullptr;
	}
	const int32 RegionIndex = (Floor - 1) / FloorsPerRegion;
	return Regions.IsValidIndex(RegionIndex) ? &Regions[RegionIndex] : nullptr;
}

const FWHFloorModeEntry* UWHDungeonConfigData::GetEntryForFloor(int32 Floor, int32 EntryIndex) const
{
	const TArray<FWHFloorModeEntry>* Entries = GetFloorEntries(GetRegionForFloor(Floor), Floor);
	return Entries && Entries->IsValidIndex(EntryIndex) ? &(*Entries)[EntryIndex] : nullptr;
}

TArray<TObjectPtr<UWHFloorModeData>> UWHDungeonConfigData::GetModeCandidatesForFloor(int32 Floor) const
{
	TArray<TObjectPtr<UWHFloorModeData>> Candidates;
	const TArray<FWHFloorModeEntry>* EntryList = GetFloorEntries(GetRegionForFloor(Floor), Floor);
	if (!EntryList)
	{
		return Candidates;
	}
	const TArray<FWHFloorModeEntry>& Entries = *EntryList;
	Candidates.Reserve(Entries.Num());
	for (const FWHFloorModeEntry& Entry : Entries)
	{
		Candidates.Add(Entry.FloorMode);
	}
	return Candidates;
}

FDungeonLayoutStruct UWHDungeonConfigData::MakeLayout(const UWHFloorModeData* Mode) const
{
	FDungeonLayoutStruct Layout;
	if (!Mode)
	{
		return Layout;
	}

	Layout.StartRoomClass = Mode->StartRoomClass;
	Layout.RoomSet = Mode->RoomSet;
	Layout.IntermediateRoomCount = Mode->IntermediateRoomCount;
	Layout.MaxPortalsPerRoom = Mode->MaxPortalsPerRoom;
	Layout.MaxNodesPerDepth = Mode->MaxNodesPerDepth;
	Layout.bForceFirstBranch = Mode->bForceFirstBranch;
	Layout.BranchChance = Mode->BranchChance;
	Layout.ConvergeChance = Mode->ConvergeChance;
	Layout.FourNodeConvergeChance = Mode->FourNodeConvergeChance;
	Layout.PortalStyles = Mode->PortalStyles;
	Layout.FinalRooms = Mode->PreBonfireRooms;
	Layout.FinalRooms.Add(Mode->BonfireRoomClass);
	Layout.MonsterSet = Mode->MonsterSet;
	Layout.TreasureSet = Mode->TreasureSet;
	Layout.TrapSet = Mode->TrapSet;
	Layout.FloorTrapSet = Mode->FloorTrapSet;
	Layout.WallTrapSet = Mode->WallTrapSet;
	Layout.LocalContentSpawnChance = Mode->LocalContentSpawnChance;
	Layout.PuzzleSet = Mode->PuzzleSet;
	Layout.PuzzleCount = Mode->PuzzleCount;
	Layout.SecretMerchantSet = Mode->SecretMerchantSet;
	Layout.SecretMerchantCount = Mode->SecretMerchantCount;
	return Layout;
}

bool UWHDungeonSettings::GetFirstRegionText(FText& OutName, FText& OutLore) const
{
	const IAssetRegistry& AssetRegistry = FAssetRegistryModule::GetRegistry();
	const FAssetData Asset = AssetRegistry.GetAssetByObjectPath(DungeonConfig.ToSoftObjectPath());
	return Asset.IsValid()
		&& Asset.GetTagValue(UWHDungeonConfigData::FirstRegionNameTag, OutName)
		&& Asset.GetTagValue(UWHDungeonConfigData::FirstRegionLoreTag, OutLore);
}
