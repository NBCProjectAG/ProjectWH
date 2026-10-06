#include "WHAugmentSelectViewModel.h"
#include "Engine/DataTable.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "WH/AbilitySystem/Component/WHAugmentComponent.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Record/WHRecordSettings.h"

#define LOCTEXT_NAMESPACE "WHAugmentSelect"

namespace
{
	const EWHElementType CardElements[] = { EWHElementType::Fire, EWHElementType::Ice, EWHElementType::Lightning };
}

UWHAugmentSelectViewModel::UWHAugmentSelectViewModel()
{
	Card1 = CreateDefaultSubobject<UWHAugmentCardViewModel>(TEXT("Card1"));
	Card2 = CreateDefaultSubobject<UWHAugmentCardViewModel>(TEXT("Card2"));
	Card3 = CreateDefaultSubobject<UWHAugmentCardViewModel>(TEXT("Card3"));
}

void UWHAugmentSelectViewModel::Bind(APlayerController* InController)
{
	Super::Bind(InController);
	if (InController && UGameplayMessageSubsystem::HasInstance(InController))
	{
		UGameplayMessageSubsystem& MessageSubsystem = UGameplayMessageSubsystem::Get(InController);
		OfferListener = MessageSubsystem.RegisterListener(WHMessageTags::Augment_OfferReceived, this, &ThisClass::HandleOffer);
		ElementListener = MessageSubsystem.RegisterListener(WHMessageTags::Augment_ElementSelectionPrompted, this, &ThisClass::HandleElementPrompt);
	}
}

void UWHAugmentSelectViewModel::Unbind()
{
	OfferListener.Unregister();
	ElementListener.Unregister();
	Close();
	Super::Unbind();
}

bool UWHAugmentSelectViewModel::IsForLocalPawn(const FWHAugmentOfferMessageStruct& Message) const
{
	const APlayerController* PC = GetController();
	return PC && Message.Owner && Message.Owner == PC->GetPawn();
}

void UWHAugmentSelectViewModel::HandleOffer(FGameplayTag Channel, const FWHAugmentOfferMessageStruct& Message)
{
	if (!IsForLocalPawn(Message))
	{
		return;
	}

	CardNodeIDs = Message.CandidateNodeIDs;
	for (int32 Index = 0; Index < CardCount; ++Index)
	{
		const FWHAugmentNodeRow* Row = CardNodeIDs.IsValidIndex(Index) ? FindNodeRow(CardNodeIDs[Index]) : nullptr;
		GetCard(Index)->SetContent(Row ? Row->DisplayName : FText::GetEmpty(), Row ? Row->Description : FText::GetEmpty());
	}
	Open(false, Message.SelectEndTimeSeconds);
}

void UWHAugmentSelectViewModel::HandleElementPrompt(FGameplayTag Channel, const FWHAugmentOfferMessageStruct& Message)
{
	if (!IsForLocalPawn(Message))
	{
		return;
	}

	CardNodeIDs.Reset();
	Card1->SetContent(LOCTEXT("Fire", "불"), LOCTEXT("FireDesc", "스킬이 불 속성이 됩니다"));
	Card2->SetContent(LOCTEXT("Ice", "얼음"), LOCTEXT("IceDesc", "스킬이 얼음 속성이 됩니다"));
	Card3->SetContent(LOCTEXT("Lightning", "번개"), LOCTEXT("LightningDesc", "스킬이 번개 속성이 됩니다"));
	Open(true, -1.f);
}

void UWHAugmentSelectViewModel::SelectCard(int32 CardIndex)
{
	if (!bVisible || CardIndex < 0 || CardIndex >= CardCount)
	{
		return;
	}

	APlayerController* PC = GetController();
	if (bElementMode)
	{
		UWHAugmentComponent* AugmentComponent = PC && PC->GetPawn() ? PC->GetPawn()->FindComponentByClass<UWHAugmentComponent>() : nullptr;
		if (AugmentComponent)
		{
			AugmentComponent->RequestSelectStartingElement(CardElements[CardIndex]);
		}
	}
	else if (CardNodeIDs.IsValidIndex(CardIndex))
	{
		// 증강 컴포넌트가 이 메시지를 받아 서버로 보낸다
		FWHAugmentSelectedMessage Message;
		Message.NodeID = CardNodeIDs[CardIndex];
		WHMessageTags::Broadcast(PC, WHMessageTags::Augment_Selected, Message);
	}
	Close();
}

void UWHAugmentSelectViewModel::Open(bool bInElementMode, float InEndTimeSeconds)
{
	UE_MVVM_SET_PROPERTY_VALUE(bElementMode, bInElementMode);
	UE_MVVM_SET_PROPERTY_VALUE(TitleText, bInElementMode ? LOCTEXT("ElementTitle", "원소 선택") : LOCTEXT("AugmentTitle", "증강 선택"));
	EndTimeSeconds = InEndTimeSeconds;
	UpdateRemainingSeconds();

	APlayerController* PC = GetController();
	if (PC && EndTimeSeconds >= 0.f)
	{
		PC->GetWorldTimerManager().SetTimer(CountdownTimer, this, &ThisClass::UpdateRemainingSeconds, 0.2f, true);
	}

	if (UE_MVVM_SET_PROPERTY_VALUE(bVisible, true))
	{
		OnVisibilityChanged.Broadcast(true);
	}
}

void UWHAugmentSelectViewModel::Close()
{
	if (APlayerController* PC = GetController())
	{
		PC->GetWorldTimerManager().ClearTimer(CountdownTimer);
	}
	EndTimeSeconds = -1.f;
	UE_MVVM_SET_PROPERTY_VALUE(RemainingSeconds, -1);

	if (UE_MVVM_SET_PROPERTY_VALUE(bVisible, false))
	{
		OnVisibilityChanged.Broadcast(false);
	}
}

void UWHAugmentSelectViewModel::UpdateRemainingSeconds()
{
	if (EndTimeSeconds < 0.f)
	{
		UE_MVVM_SET_PROPERTY_VALUE(RemainingSeconds, -1);
		UE_MVVM_SET_PROPERTY_VALUE(TimerVisibility, ESlateVisibility::Collapsed);
		return;
	}

	const int32 Seconds = FMath::Max(0, FMath::CeilToInt(EndTimeSeconds - GetServerTimeSeconds()));
	if (UE_MVVM_SET_PROPERTY_VALUE(RemainingSeconds, Seconds) || TimerText.IsEmpty())
	{
		UE_MVVM_SET_PROPERTY_VALUE(TimerText, FText::Format(LOCTEXT("Timer", "{0}초 안에 고르지 않으면 무작위로 선택됩니다"), Seconds));
	}
	UE_MVVM_SET_PROPERTY_VALUE(TimerVisibility, ESlateVisibility::HitTestInvisible);
	if (Seconds <= 0)
	{
		// 서버가 후보 중 하나를 무작위로 적용한다
		Close();
	}
}

UWHAugmentCardViewModel* UWHAugmentSelectViewModel::GetCard(int32 Index) const
{
	switch (Index)
	{
	case 0:		return Card1;
	case 1:		return Card2;
	default:	return Card3;
	}
}

const FWHAugmentNodeRow* UWHAugmentSelectViewModel::FindNodeRow(FName NodeID)
{
	for (const TSoftObjectPtr<UDataTable>& TablePtr : GetDefault<UWHRecordSettings>()->AugmentTables)
	{
		if (const UDataTable* Table = TablePtr.LoadSynchronous())
		{
			if (const FWHAugmentNodeRow* Row = Table->FindRow<FWHAugmentNodeRow>(NodeID, TEXT("AugmentSelect"), false))
			{
				return Row;
			}
		}
	}
	return nullptr;
}

#undef LOCTEXT_NAMESPACE
