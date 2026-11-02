#include "WHDungeonConfigData.h"
#include "WHFloorModeData.h"
#include "Connectors/DungeonClosingWall.h"
#include "Connectors/DungeonDoor.h"
#include "Rooms/DungeonRoomBase.h"

const FWHChapterConfig* UWHDungeonConfigData::GetChapterForFloor(int32 Floor, int32 FloorsPerChapter) const
{
	if (Floor < 1 || FloorsPerChapter < 1 || Chapters.IsEmpty())
	{
		return nullptr;
	}
	const int32 ChapterIndex = (Floor - 1) / FloorsPerChapter;
	return Chapters.IsValidIndex(ChapterIndex) ? &Chapters[ChapterIndex] : nullptr;
}

const FWHFloorModeEntry* UWHDungeonConfigData::GetEntryForFloor(int32 Floor, int32 FloorsPerChapter, int32 EntryIndex) const
{
	const FWHChapterConfig* Chapter = GetChapterForFloor(Floor, FloorsPerChapter);
	if (!Chapter)
	{
		return nullptr;
	}
	const TArray<FWHFloorModeEntry>& Entries = Floor % FloorsPerChapter == 0
		? Chapter->ChapterFinalFloorRooms : Chapter->NormalFloorRooms;
	return Entries.IsValidIndex(EntryIndex) ? &Entries[EntryIndex] : nullptr;
}

TArray<TObjectPtr<UWHFloorModeData>> UWHDungeonConfigData::GetModeCandidatesForFloor(int32 Floor, int32 FloorsPerChapter) const
{
	TArray<TObjectPtr<UWHFloorModeData>> Candidates;
	if (Floor < 1 || FloorsPerChapter < 1)
	{
		return Candidates;
	}
	const bool bFinalFloor = Floor % FloorsPerChapter == 0;
	if (Chapters.IsEmpty())
	{
		return bFinalFloor ? ChapterFinalFloorModes : NormalFloorModes;
	}
	const FWHChapterConfig* Chapter = GetChapterForFloor(Floor, FloorsPerChapter);
	if (!Chapter)
	{
		return Candidates;
	}
	const TArray<FWHFloorModeEntry>& Entries = bFinalFloor ? Chapter->ChapterFinalFloorRooms : Chapter->NormalFloorRooms;
	Candidates.Reserve(Entries.Num());
	for (const FWHFloorModeEntry& Entry : Entries)
	{
		Candidates.Add(Entry.FloorMode);
	}
	return Candidates;
}

FDungeonLayoutStruct UWHDungeonConfigData::MakeLayout(const UWHFloorModeData* Mode, const FWHChapterConfig* Chapter,
	const FWHFloorModeEntry* Entry) const
{
	FDungeonLayoutStruct Layout;
	Layout.StartRoomClass = StartRoomClass;
	if (Chapter && Chapter->StartRoomClass)
	{
		Layout.StartRoomClass = Chapter->StartRoomClass;
	}
	if (Mode && Mode->StartRoomClass)
	{
		Layout.StartRoomClass = Mode->StartRoomClass;
	}
	if (Entry && Entry->StartRoomClass)
	{
		Layout.StartRoomClass = Entry->StartRoomClass;
	}
	Layout.ClosingWallClass = ClosingWallClass;
	if (Chapter && Chapter->ClosingWallClass)
	{
		Layout.ClosingWallClass = Chapter->ClosingWallClass;
	}
	if (Entry && Entry->ClosingWallClass)
	{
		Layout.ClosingWallClass = Entry->ClosingWallClass;
	}
	if (!Mode)
	{
		return Layout;
	}

	Layout.RoomSet = Mode->RoomSet;
	Layout.RoomCount = Mode->RoomCount;
	Layout.bUsePortalGraph = true;
	Layout.IntermediateRoomCount = Mode->IntermediateRoomCount;
	Layout.MaxPortalsPerRoom = Mode->MaxPortalsPerRoom;
	Layout.MaxNodesPerDepth = Mode->MaxNodesPerDepth;
	Layout.BranchChance = Mode->BranchChance;
	Layout.PortalStyles = Mode->PortalStyles;
	Layout.FinalRooms = Mode->PreBonfireRooms;
	TSubclassOf<ADungeonRoomBase> SelectedBonfireRoom = BonfireRoomClass;
	if (Chapter && Chapter->BonfireRoomClass)
	{
		SelectedBonfireRoom = Chapter->BonfireRoomClass;
	}
	if (Mode->BonfireRoomClass)
	{
		SelectedBonfireRoom = Mode->BonfireRoomClass;
	}
	if (Entry && Entry->BonfireRoomClass)
	{
		SelectedBonfireRoom = Entry->BonfireRoomClass;
	}
	Layout.FinalRooms.Add(SelectedBonfireRoom);
	if (Mode->Progression == EWHRoomProgressionType::LockedRooms)
	{
		TSubclassOf<ADungeonDoor> SelectedDoor = DoorClass;
		if (Chapter && Chapter->DoorClass)
		{
			SelectedDoor = Chapter->DoorClass;
		}
		if (Entry && Entry->DoorClass)
		{
			SelectedDoor = Entry->DoorClass;
		}
		Layout.ConnectorClass = SelectedDoor;
	}
	else
	{
		Layout.ConnectorClass = Entry && Entry->PassageClass ? Entry->PassageClass
			: Chapter && Chapter->PassageClass ? Chapter->PassageClass : PassageClass;
	}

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
