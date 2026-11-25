#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameFramework/Actor.h"
#include "WHTreasureChest.generated.h"

class USoundAttenuation;
class USoundBase;
class UStaticMeshComponent;
class UWHLootComponent;

/**
 * AWHTreasureChest — PCG 던전에 스폰하는 보물상자.
 * 시체 루팅과 같은 UWHLootComponent를 쓴다: 처음부터 루팅 가능, 사람마다 따로(개인 몫), F로 열기, 자동 루팅 없음.
 * 메시와 드롭 테이블(Loot Component)은 BP 자식에서 채운다.
 */
UCLASS()
class PROJECTWH_API AWHTreasureChest : public AActor
{
	GENERATED_BODY()

public:
	AWHTreasureChest();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** Keep an escort reward visible but unlootable until the wagon arrives. Server only. */
	void SetEscortRewardLocked(bool bLocked);
	/** Override this escort chest's BP fallback loot with a validated data-table row. */
	bool ConfigureEscortLootProfile(const FDataTableRowHandle& Profile);
	/** Called by the loot component on the first successful F interaction; replicated for lid VFX. */
	void NotifyLootInteracted();

protected:
	/** 상자가 처음 열릴 때 근처 모두에게 나는 소리 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Chest|Sound")
	TObjectPtr<USoundBase> OpenSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Chest|Sound")
	TObjectPtr<USoundAttenuation> OpenSoundAttenuation;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Chest")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Chest")
	TObjectPtr<UWHLootComponent> LootComponent;

	/** Implement in the chest BP to animate a separate lid mesh. Runs on server and clients. */
	UFUNCTION(BlueprintImplementableEvent, Category = "WH|Chest")
	void OnChestOpened();

private:
	UFUNCTION() void OnRep_EscortRewardLocked();
	UFUNCTION() void OnRep_Opened();
	UPROPERTY(ReplicatedUsing=OnRep_EscortRewardLocked) bool bEscortRewardLocked = false;
	UPROPERTY(ReplicatedUsing=OnRep_Opened) bool bOpened = false;
};
