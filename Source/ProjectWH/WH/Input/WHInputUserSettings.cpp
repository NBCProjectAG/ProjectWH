#include "WHInputUserSettings.h"

void UWHInputUserSettings::MapPlayerKeyWithSwap(FName MappingName, FKey NewKey, FGameplayTagContainer& FailureReason, EPlayerMappableKeySlot Slot)
{
	const UEnhancedPlayerMappableKeyProfile* Profile = GetActiveKeyProfile();
	if (!Profile)
	{
		return;
	}

	FMapPlayerKeyArgs Args;
	Args.MappingName = MappingName;
	Args.Slot = Slot;
	const FPlayerKeyMapping* Current = Profile->FindKeyMapping(Args);
	const FKey OldKey = Current ? Current->GetCurrentKey() : EKeys::Invalid;
	if (OldKey == NewKey)
	{
		return;
	}

	// 새 키를 이미 쓰는 칸을 먼저 모은다 (바꾸는 도중에 같은 목록을 순회하지 않도록)
	TArray<FMapPlayerKeyArgs> Conflicts;
	TArray<FName> ConflictingNames;
	Profile->GetMappingNamesForKey(NewKey, ConflictingNames);
	for (const FName& OtherName : ConflictingNames)
	{
		const FKeyMappingRow* Row = Profile->FindKeyMappingRow(OtherName);
		if (!Row)
		{
			continue;
		}
		for (const FPlayerKeyMapping& Mapping : Row->Mappings)
		{
			if (Mapping.GetCurrentKey() == NewKey && !(OtherName == MappingName && Mapping.GetSlot() == Slot))
			{
				FMapPlayerKeyArgs& Conflict = Conflicts.AddDefaulted_GetRef();
				Conflict.MappingName = OtherName;
				Conflict.Slot = Mapping.GetSlot();
			}
		}
	}

	// 충돌한 동작에는 이 동작의 원래 키를 준다. 원래 키가 없었으면 비운다.
	for (FMapPlayerKeyArgs& Conflict : Conflicts)
	{
		if (OldKey.IsValid())
		{
			Conflict.NewKey = OldKey;
			MapPlayerKey(Conflict, FailureReason);
		}
		else
		{
			UnMapPlayerKey(Conflict, FailureReason);
		}
	}

	Args.NewKey = NewKey;
	MapPlayerKey(Args, FailureReason);
}
