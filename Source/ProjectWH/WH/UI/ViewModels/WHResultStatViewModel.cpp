#include "WHResultStatViewModel.h"

void UWHResultStatViewModel::SetRow(const FText& InLabel, const FText& InValue, bool bNewRecord)
{
	UE_MVVM_SET_PROPERTY_VALUE(Label, InLabel);
	UE_MVVM_SET_PROPERTY_VALUE(Value, InValue);
	UE_MVVM_SET_PROPERTY_VALUE(RowVisibility, ESlateVisibility::SelfHitTestInvisible);
	UE_MVVM_SET_PROPERTY_VALUE(HeaderVisibility, ESlateVisibility::Collapsed);
	UE_MVVM_SET_PROPERTY_VALUE(NewRecordVisibility, bNewRecord ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
}

void UWHResultStatViewModel::SetHeader(const FText& InLabel)
{
	UE_MVVM_SET_PROPERTY_VALUE(Label, InLabel);
	UE_MVVM_SET_PROPERTY_VALUE(Value, FText::GetEmpty());
	UE_MVVM_SET_PROPERTY_VALUE(RowVisibility, ESlateVisibility::Collapsed);
	UE_MVVM_SET_PROPERTY_VALUE(HeaderVisibility, ESlateVisibility::SelfHitTestInvisible);
	UE_MVVM_SET_PROPERTY_VALUE(NewRecordVisibility, ESlateVisibility::Collapsed);
}
