#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "GameplayTagContainer.h"
#include "UObject/PrimaryAssetId.h"
#include "WH/Record/WHStatTypes.h"
#include "WH/Item/Types/WHItemCategoryType.h"
#include "WHPlayerState.generated.h"

class UWHMerchantComponent;
struct FWHPlayerRunResultStruct;
struct FWHRunSavePlayerStruct;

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

	/** 서버: 이 플레이어의 영웅 (UWHHeroData ID). 접속 옵션 ?Hero=를 AWHGameMode::InitNewPlayer가 걸러서 넣는다. */
	FPrimaryAssetId GetHeroId() const { return HeroId; }
	void SetHeroId(const FPrimaryAssetId& InHeroId) { HeroId = InHeroId; }

	/**
	 * 서버: 증강 노드가 적용될 때마다 호출 (UWHAugmentComponent). 직접 고른 것 / 시간 초과 강제 선택 / 시작 속성 구분 없이 적용 순서대로 쌓인다.
	 * bStartingElement = 원소 선택으로 자동 적용된 노드 (획득한 증강 수 / 가장 많이 고른 증강에서 제외)
	 */
	void AddPickedAugment(FName NodeID, bool bStartingElement = false, bool bDevApplied = false);

	/** 서버: 개발 도구로 적용한 증강 되돌리기 등 스킬창 표시 목록 초기화 */
	void ClearSkillAugmentOrder();

	// --- 한 판 통계 (RECORDS.md §4.1). 서버가 세고 본인에게만 복제 ---

	/** 서버: 합산 통계에 더한다 */
	void AddStat(EWHStatType Type, int64 Amount = 1);

	/** 서버: 최고 기록 통계 (한 방 최대 대미지 등)를 갱신한다 */
	void MaxStat(EWHStatType Type, int64 Value);

	/** 서버: 값을 그대로 넣는다 (탐험 시간) */
	void SetStat(EWHStatType Type, int64 Value);

	/** 이번 판 통계 값. 서버와 본인 클라에서만 의미 있다 */
	UFUNCTION(BlueprintPure, Category = "WH|Record")
	int64 GetStat(EWHStatType Type) const;

	const TArray<int64>& GetRunStats() const { return RunStats; }

	/** 서버: 인벤토리에 아이템이 들어옴 (루팅/구매). 종류별 획득 수 + 획득 목록 */
	void RecordItemAcquired(FName ItemId, int32 Count);

	/** 서버: 상인과 거래 (bBought = 구매, false = 판매). 종류별 구매/판매 수 */
	void RecordItemTraded(FName ItemId, int32 Count, bool bBought);

	/** 서버: 몬스터 막타 (종류별 처치 수) */
	void RecordMonsterKill(const FGameplayTag& Species, bool bBoss);

	/** 서버: 몬스터에게 맞음 (죽으면 이 종류가 사망 원인) */
	void SetLastDamagerSpecies(const FGameplayTag& Species) { LastDamagerSpecies = Species; }

	/** 서버: 실제로 죽음 (부활 유물로 막힌 건 제외) — 사망 수 + 사망 원인 */
	void RecordDeath();

	/** 서버: 1층 첫 방에서 원소를 고름 */
	void SetStartingElement(FName InElement);

	UFUNCTION(BlueprintPure, Category = "WH|Record")
	FName GetStartingElement() const { return StartingElement; }

	/** 서버: 결과 패킷에 들어갈 이 플레이어의 한 판 결과 */
	void FillRunResult(FWHPlayerRunResultStruct& OutResult) const;

	/** 서버: 솔로 런 중단 저장. 영웅/원소/증강/골드/체력·마나 + 인벤/장비 능력치/유물/퀵슬롯 */
	void SaveRunState(FWHRunSavePlayerStruct& OutState) const;

	/** 서버: 이어 하기. 폰을 받은 직후에 부른다 (증강·체력은 캐릭터에 건다). 영웅은 접속할 때 저장된 것으로 맞춰 둔다 */
	void LoadRunState(const FWHRunSavePlayerStruct& InState);

	/** 이번 런에서 적용된 증강 노드 (DT_WHAugmentNodes RowName). 결과 화면 "이번 런에 탄 테크트리" 표시용. 본인에게만 복제된다. */
	UFUNCTION(BlueprintPure, Category = "WH|Augment")
	const TArray<FName>& GetPickedAugmentHistory() const { return PickedAugmentHistory; }

	/** 적용된 증강 목록이 바뀌었을 때 (서버/호스트는 추가 즉시, 클라이언트는 복제 수신 시). 스킬창 아이콘 갱신용 */
	FSimpleMulticastDelegate OnPickedAugmentsChanged;

	/** 스킬창 아이콘용: 적용된 노드를 적용 순서대로. 개발 도구로 적용한 것도 들어가며 결과 기록(PickedAugmentHistory)에는 안 들어간다. 본인에게만 복제된다 */
	const TArray<FName>& GetSkillAugmentOrder() const { return SkillAugmentOrder; }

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

	UFUNCTION()
	void OnRep_PickedAugmentHistory();

	UPROPERTY(ReplicatedUsing = OnRep_PickedAugmentHistory)
	TArray<FName> PickedAugmentHistory;

	UPROPERTY(ReplicatedUsing = OnRep_PickedAugmentHistory)
	TArray<FName> SkillAugmentOrder;

	UPROPERTY(Replicated)
	bool bAutoLootEnabled = false;

	int32 PartySlot = 0;

	FPrimaryAssetId HeroId;

	/** 본인 클라: 통계가 바뀌면 기록 서브시스템에 "진행 중인 판"으로 알린다 (중간 이탈/크래시 대비, RECORDS.md §4.4) */
	UFUNCTION()
	void OnRep_RunStats();

	/** 인덱스 = EWHStatType. PlayerState 복제 주기로 묶여서 간다 */
	UPROPERTY(ReplicatedUsing = OnRep_RunStats)
	TArray<int64> RunStats;

	/** 다른 플레이어 화면에서도 원소별 겉모습(오오라 등)을 보여야 해서 모두에게 복제한다 */
	UPROPERTY(ReplicatedUsing = OnRep_StartingElement)
	FName StartingElement;

	UFUNCTION()
	void OnRep_StartingElement();

	/** 서버: 결과 패킷용 (복제 안 함) */
	TMap<FName, int32> AcquiredItems;
	TArray<FName> ChosenAugments;
	TMap<FGameplayTag, int32> MonsterKills;
	TArray<FGameplayTag> DeathCauses;
	FGameplayTag LastDamagerSpecies;

	/** 서버: 아이템 표의 Category */
	EWHItemCategoryType FindItemCategory(FName ItemId) const;
};
