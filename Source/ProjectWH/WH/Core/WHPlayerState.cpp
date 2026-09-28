#include "WHPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "GridInventoryComponent.h"
#include "WHGameMode.h"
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

void AWHPlayerState::Server_VotePortal_Implementation(bool bAgree)
{
	if (AWHGameMode* GameMode = GetWorld()->GetAuthGameMode<AWHGameMode>())
	{
		GameMode->NotifyPortalVote(this, bAgree);
	}
}

void AWHPlayerState::Client_OpenMerchant_Implementation(UWHMerchantComponent* Merchant)
{
	FWHMerchantOpenedMessageStruct Message;
	Message.Merchant = Merchant;
	WHMessageTags::Broadcast(this, WHMessageTags::Merchant_Opened, Message);
}

void AWHPlayerState::Client_NotifyGoldNotEnough_Implementation(int32 Required)
{
	FWHGoldNotEnoughMessageStruct Message;
	Message.Gold = Gold;
	Message.Required = Required;
	WHMessageTags::Broadcast(this, WHMessageTags::Gold_NotEnough, Message);
}

void AWHPlayerState::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		if (UGridInventoryComponent* Inventory = FindComponentByClass<UGridInventoryComponent>())
		{
			Inventory->OnInventoryChanged.AddDynamic(this, &AWHPlayerState::HandleInventoryChanged);
		}
	}
}

int32 AWHPlayerState::CountFreeInventoryCells() const
{
	const UGridInventoryComponent* Inventory = FindComponentByClass<UGridInventoryComponent>();
	if (!Inventory)
	{
		return 0;
	}
	const FIntPoint Size = Inventory->GetGridSize();
	int32 Free = 0;
	for (int32 Y = 0; Y < Size.Y; ++Y)
	{
		for (int32 X = 0; X < Size.X; ++X)
		{
			Free += Inventory->GetItemAt(FIntPoint(X, Y)).IsValid() ? 0 : 1;
		}
	}
	return Free;
}

void AWHPlayerState::HandleInventoryChanged()
{
	// 루팅으로 스택만 늘어난 건 빈칸이 안 늘어서 무시된다. 버리기/사용/장착/판매로 칸이 비면 다시 알릴 수 있다.
	if (bInventoryFullNotified && CountFreeInventoryCells() > FreeCellsAtFullNotify)
	{
		bInventoryFullNotified = false;
	}
}

void AWHPlayerState::NotifyInventoryFull(FName ItemId, bool bForce)
{
	if (!HasAuthority() || (!bForce && bInventoryFullNotified))
	{
		return;
	}
	bInventoryFullNotified = true;
	FreeCellsAtFullNotify = CountFreeInventoryCells();
	UE_LOG(LogTemp, Log, TEXT("[WHInventory] %s inventory full (%s, force=%d)"), *GetPlayerName(), *ItemId.ToString(), bForce);
	Client_NotifyInventoryFull(ItemId);
}

void AWHPlayerState::Client_NotifyInventoryFull_Implementation(FName ItemId)
{
	FWHInventoryFullMessageStruct Message;
	Message.ItemId = ItemId;
	WHMessageTags::Broadcast(this, WHMessageTags::Inventory_Full, Message);
}
