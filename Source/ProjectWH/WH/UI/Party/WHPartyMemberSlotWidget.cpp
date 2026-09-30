#include "WHPartyMemberSlotWidget.h"
#include "Components/TextBlock.h"

namespace
{
	void SetShown(UWidget* Widget, bool bShown)
	{
		if (Widget)
		{
			Widget->SetVisibility(bShown ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		}
	}
}

void UWHPartyMemberSlotWidget::SetMember(const FString& Name, bool bHost, bool bReady)
{
	NameText->SetText(FText::FromString(Name));
	SetShown(HostIcon, bHost);
	SetShown(ReadyMark, bReady);
	SetShown(Portrait, true);
	if (ClassText)
	{
		ClassText->SetText(DefaultClassName);
	}
}

void UWHPartyMemberSlotWidget::SetEmpty()
{
	NameText->SetText(EmptyText);
	SetShown(HostIcon, false);
	SetShown(ReadyMark, false);
	SetShown(Portrait, false);
	if (ClassText)
	{
		ClassText->SetText(FText::GetEmpty());
	}
}
