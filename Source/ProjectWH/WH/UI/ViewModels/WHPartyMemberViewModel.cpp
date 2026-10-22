#include "WHPartyMemberViewModel.h"

#define LOCTEXT_NAMESPACE "WHPartyMember"

namespace
{
	ESlateVisibility ToShown(bool bShown)
	{
		return bShown ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden;
	}
}

void UWHPartyMemberViewModel::SetMember(const FString& InName, bool bHost, bool bReady, const FText& InHeroName)
{
	UE_MVVM_SET_PROPERTY_VALUE(Name, FText::FromString(InName));
	UE_MVVM_SET_PROPERTY_VALUE(HeroName, InHeroName);
	UE_MVVM_SET_PROPERTY_VALUE(HostIconVisibility, ToShown(bHost));
	UE_MVVM_SET_PROPERTY_VALUE(ReadyVisibility, ToShown(bReady));
	UE_MVVM_SET_PROPERTY_VALUE(PortraitVisibility, ToShown(true));
}

void UWHPartyMemberViewModel::SetEmpty()
{
	UE_MVVM_SET_PROPERTY_VALUE(Name, LOCTEXT("EmptySlot", "빈 자리"));
	UE_MVVM_SET_PROPERTY_VALUE(HeroName, FText::GetEmpty());
	UE_MVVM_SET_PROPERTY_VALUE(HostIconVisibility, ToShown(false));
	UE_MVVM_SET_PROPERTY_VALUE(ReadyVisibility, ToShown(false));
	UE_MVVM_SET_PROPERTY_VALUE(PortraitVisibility, ToShown(false));
}

#undef LOCTEXT_NAMESPACE
