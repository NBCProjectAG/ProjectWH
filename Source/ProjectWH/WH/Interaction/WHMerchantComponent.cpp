#include "WHMerchantComponent.h"
#include "WHInteractionComponent.h"
#include "Engine/DataTable.h"
#include "GameFramework/Pawn.h"
#include "GridInventoryComponent.h"
#include "GridInventoryItem.h"
#include "Net/UnrealNetwork.h"
#include "WH/Core/WHPlayerState.h"
#include "WH/Core/WHGameState.h"
#include "WH/Item/Components/WHRelicComponent.h"
#include "WH/Item/Types/WHItemCategoryType.h"
#include "WH/Item/Types/WHItemDefinitionRowStruct.h"
#include "WH/Item/Settings/WHItemPriceProjectSettings.h"
#include "WH/Item/Data/WHItemPriceRulesDataAsset.h"

UWHMerchantComponent::UWHMerchantComponent()
{
	SetIsReplicatedByDefault(true);
	InteractionText = NSLOCTEXT("WHMerchant", "Trade", "거래");
}

void UWHMerchantComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UWHMerchantComponent, Offers);
	DOREPLIFETIME(UWHMerchantComponent, Purchases);
}

void UWHMerchantComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!GetOwner()->HasAuthority())
	{
		return;
	}

	// 진열 뽑기: 후보를 섞어서 앞에서 OfferCount개. 판 시드 + 스폰 순번이라 같은 시드면 같은 진열.
	AWHGameState* GS = GetWorld()->GetGameState<AWHGameState>();
	FRandomStream Stream = GS ? GS->MakeRunStream(TEXT("Merchant"), GS->ClaimContentIndex(TEXT("Merchant"))) : FRandomStream(FMath::Rand());
	Offers = OfferPool;
	for (int32 i = Offers.Num() - 1; i > 0; --i)
	{
		Offers.Swap(i, Stream.RandRange(0, i));
	}
	if (OfferCount > 0 && Offers.Num() > OfferCount)
	{
		Offers.SetNum(OfferCount);
	}
}

void UWHMerchantComponent::Interact(APawn* Instigator)
{
	if (AWHPlayerState* PS = Instigator ? Instigator->GetPlayerState<AWHPlayerState>() : nullptr)
	{
		// 만난 비밀상인 수: 이 상인과 처음 상호작용할 때 1회
		bool bAlreadyMet = false;
		MetPlayers.Add(PS, &bAlreadyMet);
		if (!bAlreadyMet)
		{
			PS->AddStat(EWHStatType::MerchantsMet);
		}
		PS->Client_OpenMerchant(this);
	}
}

int32 UWHMerchantComponent::GetRemainingStock(const APlayerState* Buyer, int32 OfferIndex) const
{
	if (!Buyer || !Offers.IsValidIndex(OfferIndex))
	{
		return 0;
	}
	int32 Bought = 0;
	for (const FWHMerchantPurchaseStruct& Purchase : Purchases)
	{
		if (Purchase.Buyer == Buyer && Purchase.OfferIndex == OfferIndex)
		{
			Bought = Purchase.Count;
			break;
		}
	}
	return FMath::Max(0, Offers[OfferIndex].Stock - Bought);
}

int32 UWHMerchantComponent::GetSellPrice(const APlayerState* Seller, FName ItemId)
{
	const UGridInventoryComponent* Inventory = Seller ? Seller->FindComponentByClass<UGridInventoryComponent>() : nullptr;
	const UDataTable* Table = Inventory ? Inventory->ItemDefinitions.Get() : nullptr;
	if (!Table || !Table->GetRowStruct() || !Table->GetRowStruct()->IsChildOf(FWHItemDefinitionRowStruct::StaticStruct()))
	{
		return 0;
	}
	const FWHItemDefinitionRowStruct* Row = Table->FindRow<FWHItemDefinitionRowStruct>(ItemId, TEXT("WHMerchant"), false);
	const UWHItemPriceProjectSettings* PriceSettings =
	GetDefault<UWHItemPriceProjectSettings>();

	const UWHItemPriceRulesDataAsset* PriceRules = PriceSettings ? PriceSettings->GetItemPriceRules() : nullptr;

	return Row && PriceRules ? PriceRules->CalculateSellPrice(*Row)	: 0;
	
}

bool UWHMerchantComponent::CanTrade(const AWHPlayerState* Trader) const
{
	// 상점 창을 연 뒤의 요청도 서버에서 거리/생존을 다시 본다
	const APawn* Pawn = Trader ? Trader->GetPawn() : nullptr;
	const UWHInteractionComponent* Interaction = Pawn ? Pawn->FindComponentByClass<UWHInteractionComponent>() : nullptr;
	return GetOwner()->HasAuthority() && Interaction && Interaction->CanReach(this);
}

bool UWHMerchantComponent::Buy(AWHPlayerState* Buyer, int32 OfferIndex)
{
	if (!CanTrade(Buyer) || GetRemainingStock(Buyer, OfferIndex) <= 0)
	{
		return false;
	}

	const FWHMerchantOfferStruct& Offer = Offers[OfferIndex];
	UGridInventoryComponent* Inventory = Buyer->FindComponentByClass<UGridInventoryComponent>();
	if (!Inventory)
	{
		return false;
	}
	if (Buyer->GetGold() < Offer.Price)
	{
		Buyer->Client_NotifyGoldNotEnough(Offer.Price);
		return false;
	}

	// 인벤토리 봉인 중: 유물만 판다 (유물 보관함으로). 장비·소모품은 사지 못한다
	const FWHItemDefinitionRowStruct* Row = Inventory->ItemDefinitions
		? Inventory->ItemDefinitions->FindRow<FWHItemDefinitionRowStruct>(Offer.ItemId, TEXT("MerchantBuy"), false)
		: nullptr;
	UWHRelicComponent* Relics = Buyer->FindComponentByClass<UWHRelicComponent>();
	if (!Row || Row->Category != EWHItemCategoryType::Relic || !Relics)
	{
		UE_LOG(LogTemp, Log, TEXT("[WHMerchant] Inventory sealed; non-relic not sold. Item=%s"), *Offer.ItemId.ToString());
		return false;
	}

	// 보관함에 들어갔을 때만 돈을 뺀다
	if (Relics->AddRelic(Offer.ItemId, 1) < 1)
	{
		Buyer->NotifyInventoryFull(Offer.ItemId, true);
		return false;
	}
	Buyer->SpendGold(Offer.Price);
	Buyer->RecordItemAcquired(Offer.ItemId, 1);
	Buyer->RecordItemTraded(Offer.ItemId, 1, true);

	FWHMerchantPurchaseStruct* Purchase = Purchases.FindByPredicate([&](const FWHMerchantPurchaseStruct& P)
	{
		return P.Buyer == Buyer && P.OfferIndex == OfferIndex;
	});
	if (!Purchase)
	{
		Purchase = &Purchases.AddDefaulted_GetRef();
		Purchase->Buyer = Buyer;
		Purchase->OfferIndex = OfferIndex;
	}
	++Purchase->Count;
	GetOwner()->ForceNetUpdate();
	return true;
}

bool UWHMerchantComponent::Sell(AWHPlayerState* Seller, const FGuid& ItemInstanceId, int32 Count)
{
	if (!CanTrade(Seller) || Count <= 0)
	{
		return false;
	}

	UGridInventoryComponent* Inventory = Seller->FindComponentByClass<UGridInventoryComponent>();
	FGridInventorySlot Slot;
	if (!Inventory || !Inventory->GetSlot(ItemInstanceId, Slot) || !Slot.Item
		|| Slot.EquippedSlot != EGridEquipmentSlot::None || Count > Slot.Item->GetQuantity())
	{
		return false;
	}

	const FName ItemId = Slot.Item->GetDefinitionId();
	const int32 Price = GetSellPrice(Seller, ItemId);
	if (Price <= 0 || Inventory->RemoveItem(ItemInstanceId, Count) != EGridInventoryResult::Success)
	{
		return false;
	}
	Seller->AddGold(Price * Count);
	Seller->RecordItemTraded(ItemId, Count, false);
	return true;
}
