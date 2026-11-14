#include "WHComboBoxString.h"

void UWHComboBoxString::SetOptionList(const TArray<FString>& InOptions)
{
	const int32 Selected = GetSelectedIndex();
	ClearOptions();
	for (const FString& Option : InOptions)
	{
		AddOption(Option);
	}
	// 목록을 갈아 끼우면 선택이 풀리므로, 같은 줄이 아직 있으면 되살린다 (선택 바인딩이 먼저 왔을 때)
	if (InOptions.IsValidIndex(Selected))
	{
		SetSelectedIndex(Selected);
	}
}

void UWHComboBoxString::HandleSelectionChanged(TSharedPtr<FString> Item, ESelectInfo::Type SelectionType)
{
	Super::HandleSelectionChanged(Item, SelectionType);
	if (SelectionType != ESelectInfo::Direct)
	{
		PickedIndex = GetSelectedIndex();
		OnIndexPicked.Broadcast();
	}
}
