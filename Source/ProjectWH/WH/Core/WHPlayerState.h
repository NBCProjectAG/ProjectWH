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

/** GMR payload: Message.Gold.NotEnough (본인 클라이언트에서만 발행) */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHGoldNotEnoughMessageStruct
{
	GENERATED_BODY()

	/** 지금 가진 골드 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Gold")
	int32 Gold = 0;

	/** 필요한 골드 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Gold")
	int32 Required = 0;
};

/** GMR payload: Message.Inventory.Full (본인 클라이언트에서만 발행) */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHInventoryFullMessageStruct
{
	GENERATED_BODY()

	/** 못 들어간 아이템 ID (여러 개면 그중 하나) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Inventory")
	FName ItemId;
};

UCLASS()
class PROJECTWH_API AWHPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	AWHPlayerState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 서버: 파티 자리 (0 = 1P). 로비 입장 순서로 정해져 ?Slot=N으로 넘어온다. 시드 난수를 플레이어별로 나누는 키. */
	int32 GetPartySlot() const { return PartySlot; }
	void SetPartySlot(int32 InSlot) { PartySlot = InSlot; }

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

	/** 화톳불 방 포탈 출발 투표 찬반 (투표창 UI에서 호출). 투표 상태는 런 페이즈 payload (bVoteInProgress, ReadyPlayers=찬성자) */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "WH|Bonfire")
	void Server_VotePortal(bool bAgree);

	/** 서버 → 본인 클라: 상점 열기 (Message.Merchant.Opened 발행) */
	UFUNCTION(Client, Reliable)
	void Client_OpenMerchant(UWHMerchantComponent* Merchant);

	/** 서버 → 본인 클라: 골드 부족 (Message.Gold.NotEnough 발행) */
	UFUNCTION(Client, Reliable)
	void Client_NotifyGoldNotEnough(int32 Required);

	/**
	 * 서버 전용: 인벤토리 가득 알림 (Message.Inventory.Full).
	 * bForce(직접 F, 구매)면 항상 보낸다. 아니면(자동 루팅) 빈칸이 새로 생기기 전까지 한 번만 — 시체가 여러 개여도 반복되지 않게.
	 */
	void NotifyInventoryFull(FName ItemId, bool bForce);

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION(Client, Reliable)
	void Client_NotifyInventoryFull(FName ItemId);

	/** 서버: 빈칸이 알림 때보다 늘었으면 다시 알릴 수 있게 한다 */
	UFUNCTION()
	void HandleInventoryChanged();

	int32 CountFreeInventoryCells() const;

	/** 서버: 자동 루팅 가득 알림을 보냈는지, 그때의 빈칸 수 */
	bool bInventoryFullNotified = false;
	int32 FreeCellsAtFullNotify = 0;

	UFUNCTION()
	void OnRep_Gold();

	void BroadcastGoldChanged();

	UPROPERTY(ReplicatedUsing = OnRep_Gold)
	int32 Gold = 0;

	UPROPERTY(Replicated)
	TArray<FName> PickedAugmentHistory;

	UPROPERTY(Replicated)
	bool bAutoLootEnabled = false;

	int32 PartySlot = 0;
};
