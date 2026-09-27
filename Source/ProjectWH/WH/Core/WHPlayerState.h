#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "WHPlayerState.generated.h"

class UWHMerchantComponent;

/** GMR payload: Message.Gold.Changed (본인 클라이언트에서만 발행) */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHGoldChangedMessageStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Gold")
	int32 Gold = 0;
};

/** GMR payload: Message.Merchant.Opened (본인 클라이언트에서만 발행) */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHMerchantOpenedMessageStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Merchant")
	TObjectPtr<UWHMerchantComponent> Merchant = nullptr;
};

UCLASS()
class PROJECTWH_API AWHPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	AWHPlayerState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 서버: 증강 노드가 적용될 때마다 호출 (UWHAugmentComponent). 직접 고른 것 / 시간 초과 강제 선택 / 시작 속성 구분 없이 적용 순서대로 쌓인다. */
	void AddPickedAugment(FName NodeID);

	/** 이번 런에서 적용된 증강 노드 (DT_WHAugmentNodes RowName). 결과 화면 "이번 런에 탄 테크트리" 표시용. 본인에게만 복제된다. */
	UFUNCTION(BlueprintPure, Category = "WH|Augment")
	const TArray<FName>& GetPickedAugmentHistory() const { return PickedAugmentHistory; }

	/**
	 * 옵션: 시체 근처에 가면 자동 루팅 (UWHLootComponent가 서버에서 판단). 기본 꺼짐.
	 * 옵션 창(로컬)에서 호출 → 서버에 전달. 저장/불러오기는 옵션 쪽에서 하고, 접속할 때마다 다시 호출해 줘야 한다.
	 */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "WH|Loot")
	void Server_SetAutoLootEnabled(bool bEnabled);

	UFUNCTION(BlueprintPure, Category = "WH|Loot")
	bool IsAutoLootEnabled() const { return bAutoLootEnabled; }

	/** 개인 골드. 본인에게만 복제되고, 바뀌면 본인 클라에서 Message.Gold.Changed 발행 */
	UFUNCTION(BlueprintPure, Category = "WH|Gold")
	int32 GetGold() const { return Gold; }

	/** 서버 전용 */
	void AddGold(int32 Amount);

	/** 서버 전용. 모자라면 false (안 빠짐) */
	bool SpendGold(int32 Amount);

	/** 상점 UI(로컬)에서 호출. 한 번에 1개 구매 */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "WH|Merchant")
	void Server_BuyFromMerchant(UWHMerchantComponent* Merchant, int32 OfferIndex);

	/** 상점 UI(로컬)에서 호출. 인벤토리 아이템(InstanceId)을 Count개 판매 */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "WH|Merchant")
	void Server_SellToMerchant(UWHMerchantComponent* Merchant, FGuid ItemInstanceId, int32 Count);

	/** 서버 → 본인 클라: 상점 열기 (Message.Merchant.Opened 발행) */
	UFUNCTION(Client, Reliable)
	void Client_OpenMerchant(UWHMerchantComponent* Merchant);

private:
	UFUNCTION()
	void OnRep_Gold();

	void BroadcastGoldChanged();

	UPROPERTY(ReplicatedUsing = OnRep_Gold)
	int32 Gold = 0;

	UPROPERTY(Replicated)
	TArray<FName> PickedAugmentHistory;

	UPROPERTY(Replicated)
	bool bAutoLootEnabled = false;
};
