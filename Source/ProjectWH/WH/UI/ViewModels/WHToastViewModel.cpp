#include "WHToastViewModel.h"
#include "GameFramework/PlayerController.h"
#include "WH/Core/WHPlayerState.h"
#include "WH/Core/Flow/WHRunPhaseTypes.h"
#include "WH/Core/Message/WHMessageTags.h"

#define LOCTEXT_NAMESPACE "WHToast"

void UWHToastViewModel::Bind(APlayerController* InController)
{
	Super::Bind(InController);
	bWasFloorCleared = false;
	if (InController && UGameplayMessageSubsystem::HasInstance(InController))
	{
		UGameplayMessageSubsystem& MessageSubsystem = UGameplayMessageSubsystem::Get(InController);
		GoldListener = MessageSubsystem.RegisterListener(WHMessageTags::Gold_NotEnough, this, &ThisClass::HandleGoldNotEnough);
		InventoryListener = MessageSubsystem.RegisterListener(WHMessageTags::Inventory_Full, this, &ThisClass::HandleInventoryFull);
		PayloadListener = MessageSubsystem.RegisterListener(WHMessageTags::Run_PayloadUpdated, this, &ThisClass::HandlePayloadUpdated);
	}
}

void UWHToastViewModel::Unbind()
{
	GoldListener.Unregister();
	InventoryListener.Unregister();
	PayloadListener.Unregister();
	if (APlayerController* PC = GetController())
	{
		PC->GetWorldTimerManager().ClearTimer(HideTimer);
	}
	HideToast();
	Super::Unbind();
}

void UWHToastViewModel::ShowToast(const FText& InText)
{
	UE_MVVM_SET_PROPERTY_VALUE(ToastText, InText);
	UE_MVVM_SET_PROPERTY_VALUE(ToastVisibility, ESlateVisibility::HitTestInvisible);
	if (APlayerController* PC = GetController())
	{
		PC->GetWorldTimerManager().SetTimer(HideTimer, this, &ThisClass::HideToast, ShowSeconds, false);
	}
}

void UWHToastViewModel::HideToast()
{
	UE_MVVM_SET_PROPERTY_VALUE(ToastVisibility, ESlateVisibility::Collapsed);
}

void UWHToastViewModel::HandleGoldNotEnough(FGameplayTag Channel, const FWHGoldNotEnoughMessageStruct& Message)
{
	ShowToast(FText::Format(LOCTEXT("GoldNotEnough", "골드가 부족합니다 ({0} / {1})"), Message.Gold, Message.Required));
}

void UWHToastViewModel::HandleInventoryFull(FGameplayTag Channel, const FWHInventoryFullMessageStruct& Message)
{
	ShowToast(LOCTEXT("InventoryFull", "인벤토리가 가득 찼습니다"));
}

void UWHToastViewModel::HandlePayloadUpdated(FGameplayTag Channel, const FWHRunPhasePayloadStruct& Payload)
{
	// 페이로드는 다른 값이 바뀔 때도 다시 오므로, 꺼짐 → 켜짐 순간에만 띄운다
	if (Payload.bFloorCleared && !bWasFloorCleared)
	{
		ShowToast(LOCTEXT("FloorCleared", "층 클리어! 화톳불로 이동하세요"));
	}
	bWasFloorCleared = Payload.bFloorCleared;
}

#undef LOCTEXT_NAMESPACE
