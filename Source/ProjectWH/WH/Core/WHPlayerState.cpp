#include "WHPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Interaction/WHMerchantComponent.h"

AWHPlayerState::AWHPlayerState()
{
}

void AWHPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(AWHPlayerState, PickedAugmentHistory, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWHPlayerState, bAutoLootEnabled, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWHPlayerState, Gold, COND_OwnerOnly);
}

void AWHPlayerState::Server_SetAutoLootEnabled_Implementation(bool bEnabled)
{
	bAutoLootEnabled = bEnabled;
}

void AWHPlayerState::AddPickedAugment(FName NodeID)
{
	if (HasAuthority())
	{
		PickedAugmentHistory.Add(NodeID);
	}
}

void AWHPlayerState::AddGold(int32 Amount)
{
	if (!HasAuthority() || Amount <= 0)
	{
		return;
	}
	Gold += Amount;
	BroadcastGoldChanged();
}

bool AWHPlayerState::SpendGold(int32 Amount)
{
	if (!HasAuthority() || Amount < 0 || Gold < Amount)
	{
		return false;
	}
	Gold -= Amount;
	BroadcastGoldChanged();
	return true;
}

void AWHPlayerState::OnRep_Gold()
{
	BroadcastGoldChanged();
}

void AWHPlayerState::BroadcastGoldChanged()
{
	// GMR은 머신 로컬: 이 골드의 주인이 조종하는 머신에서만 UI에 알린다 (서버에선 리슨/스탠드얼론 호스트일 때만)
	const APlayerController* PC = GetPlayerController();
	if (PC && PC->IsLocalController())
	{
		FWHGoldChangedMessageStruct Message;
		Message.Gold = Gold;
		WHMessageTags::Broadcast(this, WHMessageTags::Gold_Changed, Message);
	}
}

void AWHPlayerState::Server_BuyFromMerchant_Implementation(UWHMerchantComponent* Merchant, int32 OfferIndex)
{
	if (IsValid(Merchant))
	{
		Merchant->Buy(this, OfferIndex);
	}
}

void AWHPlayerState::Server_SellToMerchant_Implementation(UWHMerchantComponent* Merchant, FGuid ItemInstanceId, int32 Count)
{
	if (IsValid(Merchant))
	{
		Merchant->Sell(this, ItemInstanceId, Count);
	}
}

void AWHPlayerState::Client_OpenMerchant_Implementation(UWHMerchantComponent* Merchant)
{
	FWHMerchantOpenedMessageStruct Message;
	Message.Merchant = Merchant;
	WHMessageTags::Broadcast(this, WHMessageTags::Merchant_Opened, Message);
}
