#include "WHTreasureChest.h"
#include "WHLootComponent.h"
#include "Components/StaticMeshComponent.h"

AWHTreasureChest::AWHTreasureChest()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	// 캐릭터가 WorldDynamic 충돌체로 상호작용 대상을 찾는다
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	RootComponent = Mesh;

	LootComponent = CreateDefaultSubobject<UWHLootComponent>(TEXT("LootComponent"));
	LootComponent->bLootableFromStart = true;
	LootComponent->AutoLootRadius = 0.0f;
	LootComponent->bUseRunSeed = true;
	LootComponent->InteractionText = NSLOCTEXT("WHChest", "Open", "열기");
}
