#include "WHPartySessionEntryWidget.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

void UWHPartySessionEntryWidget::NativeConstruct()
{
	Super::NativeConstruct();
	EntryButton->OnClicked.AddUniqueDynamic(this, &UWHPartySessionEntryWidget::HandleClicked);
}

void UWHPartySessionEntryWidget::SetSession(int32 InIndex, const FWHLobbySessionEntryStruct& Entry)
{
	Index = InIndex;
	NameText->SetText(FText::FromString(Entry.RoomName));
	CountText->SetText(FText::Format(NSLOCTEXT("WHParty", "PlayerCount", "{0}명 / {1}명"), Entry.CurrentPlayers, Entry.MaxPlayers));
	EntryButton->SetIsEnabled(true);
	SetSelected(false);
}

void UWHPartySessionEntryWidget::SetEmpty()
{
	Index = INDEX_NONE;
	NameText->SetText(EmptyText);
	CountText->SetText(FText::GetEmpty());
	EntryButton->SetIsEnabled(false);
	SetSelected(false);
}

void UWHPartySessionEntryWidget::SetSelected(bool bSelected)
{
	if (SelectedFrame)
	{
		SelectedFrame->SetVisibility(bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
}

void UWHPartySessionEntryWidget::HandleClicked()
{
	OnClicked.ExecuteIfBound(Index);
}
