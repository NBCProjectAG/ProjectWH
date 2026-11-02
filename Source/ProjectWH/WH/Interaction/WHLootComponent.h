#pragma once

#include "CoreMinimal.h"
#include "WHInteractableComponent.h"
#include "GameplayTagContainer.h"
#include "Engine/DataTable.h"
#include "WH/Item/Types/WHItemStatTypes.h"
#include "WHLootComponent.generated.h"

class APlayerState;
class AWHRelicOrb;

/** GMR payload: Message.Loot.AllLooted (서버 + 전 클라이언트, OnRep에서 발행) */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHLootAllLootedMessageStruct
{
	GENERATED_BODY()

	/** 다 털린 시체/상자 액터 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Loot")
	TObjectPtr<AActor> LootOwner = nullptr;
};

/** 드롭 테이블 한 줄 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHLootEntryStruct
{
	GENERATED_BODY()

	/** 인벤토리 아이템 ID (DT_WHAllItems 행 이름) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Loot")
	FName ItemId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Loot", meta = (ClampMin = "1"))
	int32 MinCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Loot", meta = (ClampMin = "1"))
	int32 MaxCount = 1;

	/** 0~1. 1이면 항상 나옴 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Loot", meta = (ClampMin = "0", ClampMax = "1"))
	float DropChance = 1.0f;
};

// DataTable 한 행: 몬스터 종류별 보상 목록과 골드 범위.
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHLootTableRowStruct : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Loot",
		meta = (TitleProperty = "ItemId"))
	TArray<FWHLootEntryStruct> Entries;

	// 이 중 하나만 골라 지급합니다. DropChance는 뽑힐 비중으로 사용합니다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Loot",
		meta = (TitleProperty = "ItemId"))
	TArray<FWHLootEntryStruct> PickOneEntries;

	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Loot",
		meta = (ClampMin = "0"))
	int32 GoldMin = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Loot",
		meta = (ClampMin = "0"))
	int32 GoldMax = 0;
};

// 서버 전용: 같은 종류의 장비 여러 개에 대해 확정된 옵션을 보관합니다.
// UObject 참조가 없으며, 클라이언트로 직접 복제하지 않습니다.
struct FWHLootEquipmentCacheStruct
{
	// 배열 하나가 장비 한 개의 옵션입니다.
	TArray<TArray<FWHItemStatRollStruct>> EquipmentRolls;

	// 앞에서부터 지급하며, 다음에 지급할 장비의 위치를 기록합니다.
	int32 NextIndex = 0;
};

/**
 * UWHLootComponent — 몬스터 BP에 붙이는 시체 루팅 (AWHTreasureChest도 사용).
 * 주인이 죽으면(State.Debuff.Dead) 루팅 가능해진다. bLootableFromStart면 처음부터.
 *  - 개인 루팅: 플레이어마다 드롭 판정을 따로 굴려 각자 한 번씩 받는다.
 *  - F(상호작용): 자기 몫을 전부 인벤토리로. 가득 차서 안 들어간 건 시체에 남아 다시 F로 가져갈 수 있다.
 *  - 자동 루팅: AWHPlayerState의 옵션을 켠 플레이어가 AutoLootRadius 안에 오면 서버가 대신 루팅.
 * 이 플레이어에게 더 줄 게 없으면 대상에서 빠질 뿐이다.
 * 접속해서 살아 있는 전원이 다 가져가면 GMR Message.Loot.AllLooted를 낸다 (서버 + 전 클라이언트).
 * 시체 제거는 하지 않는다 — 주인(몬스터)이 이걸 받아서 판단.
 */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHLootComponent : public UWHInteractableComponent
{
	GENERATED_BODY()

	friend class AWHTreasureChest; // 상자 기본값(처음부터 루팅, 자동 루팅 끔) 설정

public:
	UWHLootComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual bool CanInteract(const APawn* Instigator) const override;
	virtual void Interact(APawn* Instigator) override;

	UFUNCTION(BlueprintPure, Category = "WH|Loot")
	bool IsLootable() const { return bLootable; }

	UFUNCTION(BlueprintPure, Category = "WH|Loot")
	bool IsAllLooted() const { return bAllLooted; }

	/** Server-only gate for room-specific no-loot monsters. Normal owners stay unchanged. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Loot")
	void SetLootSuppressed(bool bSuppressed);

	UFUNCTION(BlueprintPure, Category = "WH|Loot")
	bool IsLootSuppressed() const { return bLootSuppressed; }

	/** Configure and unlock a previously locked reward once, before any player has looted it. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "WH|Loot")
	bool ActivateLootFromProfile(const FDataTableRowHandle& InProfile);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 지정하면 이 DataTable 행의 보상 목록과 골드 범위를 사용합니다.
	// 미지정이면 기존 LootTable / GoldMin / GoldMax를 사용합니다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly,
		Category = "WH|Loot",
		meta = (RowType = "WHLootTableRowStruct"))
	FDataTableRowHandle LootProfile;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Loot")
	TArray<FWHLootEntryStruct> LootTable;

	/** 플레이어마다 받는 골드 범위 (0이면 골드 없음) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Loot", meta = (ClampMin = "0"))
	int32 GoldMin = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Loot", meta = (ClampMin = "0"))
	int32 GoldMax = 0;

	/** 자동 루팅 옵션을 켠 플레이어가 이 거리(몸 표면 기준) 안에 들어오면 자동으로 가져간다. 0이면 자동 루팅 안 함 (보물상자) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Loot", meta = (ClampMin = "0"))
	float AutoLootRadius = 300.0f;

	/** true면 죽음을 기다리지 않고 처음부터 루팅 가능 (보물상자) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Loot")
	bool bLootableFromStart = false;

	/** true면 드롭을 판 시드로 굴린다 (보물상자 — 같은 시드면 같은 내용). 몬스터 드롭은 완전 난수(false). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Loot")
	bool bUseRunSeed = false;

	/** 인벤토리 봉인 중이면 장비·소모품은 주지 않는다 (유물과 골드만) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Loot")
	bool bInventorySealed = true;

	/** 유물은 보관함에 바로 넣지 않고 이 오브로 떨군다 (주인만 F로 주울 수 있음) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Loot")
	TSubclassOf<AWHRelicOrb> RelicOrbClass;

private:
	/** 서버: 이 플레이어 몫을 인벤토리에 넣는다 (처음이면 드롭 판정부터). bAuto = 자동 루팅 (가득 참 알림 반복 안 함) */
	void Loot(APawn* Looter, bool bAuto);

	void HandleOwnerDeadTagChanged(const FGameplayTag Tag, int32 NewCount);
	void BecomeLootable();
	void TickAutoLoot();

	/** 서버: 지금 접속해서 살아 있는 전원이 FinishedLooters에 있는지 (죽은 사람은 기다리지 않음) */
	bool AreAllPlayersFinished() const;

	/** 서버: 전원 완료를 한 번만 확정하고 알린다 */
	void MarkAllLooted();

	UFUNCTION()
	void OnRep_AllLooted();

	/** 접속 중인 전원이 다 가져갔는지 (클라에서 OnRep으로 알림을 내려고 복제) */
	UPROPERTY(ReplicatedUsing = OnRep_AllLooted)
	bool bAllLooted = false;

	/** 주인이 죽어서 루팅 가능한지 (클라 안내 표시용으로 복제) */
	UPROPERTY(Replicated)
	bool bLootable = false;

	UPROPERTY(Replicated)
	bool bLootSuppressed = false;

	/** 자기 몫을 다 가져간 플레이어 (클라 안내 표시용으로 복제) */
	UPROPERTY(Replicated)
	TArray<TObjectPtr<APlayerState>> FinishedLooters;

	/** 서버: bUseRunSeed일 때 스폰 순서로 받은 순번 (AWHGameState::ClaimContentIndex) */
	int32 SeedContentIndex = INDEX_NONE;

	/** 서버: 플레이어별 아직 안 가져간 아이템 (ItemId -> 개수) */
	TMap<TWeakObjectPtr<APlayerState>, TMap<FName, int32>> PendingLoot;
	
	// 플레이어별 최초 보상 난수의 시작 시드.
	// 옵션용 난수를 따로 만들 때 사용하며 보상 난수를 소비하지 않습니다.
	TMap<TWeakObjectPtr<APlayerState>, int32> PendingOptionSeeds;

	// 플레이어별, 아이템 종류별로 아직 지급하지 않은 장비 옵션을 보관합니다.
	TMap<TWeakObjectPtr<APlayerState>,
		TMap<FName, FWHLootEquipmentCacheStruct>> PendingEquipment;

	// 인벤토리 변경 알림에서 같은 루팅 처리가 중첩 호출되는 것을 막습니다.
	bool bProcessingLoot = false;
	
	bool TryResolveLootProfile(FWHLootTableRowStruct& OutProfile) const;

	FDelegateHandle DeadTagHandle;
	FTimerHandle AutoLootTimerHandle;
};
