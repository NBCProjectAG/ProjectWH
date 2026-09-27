#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WHTreasureChest.generated.h"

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

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Chest")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Chest")
	TObjectPtr<UWHLootComponent> LootComponent;
};
