#pragma once

#include "CoreMinimal.h"
#include "WHInteractableComponent.h"
#include "WHMerchantComponent.generated.h"

class APlayerState;
class AWHPlayerState;

/** 상인 판매 물건 한 줄 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHMerchantOfferStruct
{
	GENERATED_BODY()

	/** 인벤토리 아이템 ID (DT_WHAllItems 행 이름) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Merchant")
	FName ItemId;

	/** 1개 구매 가격 (골드) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Merchant", meta = (ClampMin = "0"))
	int32 Price = 1;

	/** 플레이어마다 살 수 있는 개수 (개인 재고) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Merchant", meta = (ClampMin = "1"))
	int32 Stock = 1;
};

/** 누가 어떤 물건을 몇 개 샀는지 (개인 재고 계산용) */
USTRUCT()
struct FWHMerchantPurchaseStruct
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<APlayerState> Buyer = nullptr;

	UPROPERTY()
	int32 OfferIndex = INDEX_NONE;

	UPROPERTY()
	int32 Count = 0;
};

/**
 * UWHMerchantComponent — 비밀상인. F → 본인 화면에 상점을 연다 (Message.Merchant.Opened).
 *  - 진열: 서버가 BeginPlay에 OfferPool에서 OfferCount개를 무작위로 뽑는다 (모두에게 같은 진열).
 *  - 개인 재고: 물건마다 플레이어별로 Stock개까지.
 *  - 구매/판매 요청은 AWHPlayerState::Server_BuyFromMerchant / Server_SellToMerchant (상인은 클라 소유가 아니라 RPC를 못 받는다).
 *  - 판매가는 아이템 표(FWHItemDefinitionRowStruct::SellPrice).
 */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHMerchantComponent : public UWHInteractableComponent
{
	GENERATED_BODY()

public:
	UWHMerchantComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual void Interact(APawn* Instigator) override;

	/** 이번에 진열된 물건 */
	UFUNCTION(BlueprintPure, Category = "WH|Merchant")
	const TArray<FWHMerchantOfferStruct>& GetOffers() const { return Offers; }

	/** 이 플레이어가 OfferIndex 물건을 더 살 수 있는 개수 */
	UFUNCTION(BlueprintPure, Category = "WH|Merchant")
	int32 GetRemainingStock(const APlayerState* Buyer, int32 OfferIndex) const;

	/** 1개 판매가. 0이면 팔 수 없는 아이템 */
	UFUNCTION(BlueprintPure, Category = "WH|Merchant")
	static int32 GetSellPrice(const APlayerState* Seller, FName ItemId);

	/** 서버 전용 (AWHPlayerState RPC에서 호출) */
	bool Buy(AWHPlayerState* Buyer, int32 OfferIndex);
	bool Sell(AWHPlayerState* Seller, const FGuid& ItemInstanceId, int32 Count);

protected:
	virtual void BeginPlay() override;

	/** 진열 후보 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Merchant")
	TArray<FWHMerchantOfferStruct> OfferPool;

	/** 후보 중 몇 개를 진열할지. 0이면 전부 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Merchant", meta = (ClampMin = "0"))
	int32 OfferCount = 0;

private:
	/** 서버: 이 플레이어가 지금 상인과 거래할 수 있는 위치/상태인지 */
	bool CanTrade(const AWHPlayerState* Trader) const;

	UPROPERTY(Replicated)
	TArray<FWHMerchantOfferStruct> Offers;

	UPROPERTY(Replicated)
	TArray<FWHMerchantPurchaseStruct> Purchases;

	/** 서버: 이 상인과 상호작용한 적 있는 플레이어 (만난 비밀상인 수) */
	TSet<TWeakObjectPtr<APlayerState>> MetPlayers;
};
