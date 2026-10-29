#include "WHResultEntryViewModel.h"
#include "Engine/Texture2D.h"

void UWHResultEntryViewModel::Set(const FText& InTitle, const FText& InDetail, UTexture2D* InIcon, int32 InCount, bool bNew)
{
	UE_MVVM_SET_PROPERTY_VALUE(Title, InTitle);
	UE_MVVM_SET_PROPERTY_VALUE(Detail, InDetail);

	if (InIcon)
	{
		IconBrush.SetResourceObject(InIcon);
		IconBrush.ImageSize = FVector2D(InIcon->GetSizeX(), InIcon->GetSizeY());
		UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(IconBrush);
	}
	UE_MVVM_SET_PROPERTY_VALUE(IconVisibility, InIcon ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);

	const bool bShowCount = InCount >= 2;
	UE_MVVM_SET_PROPERTY_VALUE(CountText, bShowCount ? FText::FromString(FString::Printf(TEXT("x%d"), InCount)) : FText::GetEmpty());
	UE_MVVM_SET_PROPERTY_VALUE(CountVisibility, bShowCount ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	UE_MVVM_SET_PROPERTY_VALUE(NewVisibility, bNew ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
}
