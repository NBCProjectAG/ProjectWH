#include "WHTreasureChest.h"
#include "WHLootComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Net/UnrealNetwork.h"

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

void AWHTreasureChest::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, bEscortRewardLocked);
	DOREPLIFETIME(ThisClass, bOpened);
}

void AWHTreasureChest::NotifyLootInteracted()
{
	if (!HasAuthority() || bOpened) return;
	bOpened = true;
	OnRep_Opened();
	ForceNetUpdate();
}

void AWHTreasureChest::OnRep_Opened()
{
	if (bOpened) OnChestOpened();
}

void AWHTreasureChest::SetEscortRewardLocked(bool bLocked)
{
	if (!HasAuthority() || !LootComponent || bEscortRewardLocked == bLocked) return;
	bEscortRewardLocked = bLocked;
	LootComponent->SetLootSuppressed(bLocked);
	if (!bLocked) LootComponent->BecomeLootable();
	OnRep_EscortRewardLocked();
	ForceNetUpdate();
}

bool AWHTreasureChest::ConfigureEscortLootProfile(const FDataTableRowHandle& Profile)
{
	if (!HasAuthority() || !LootComponent || !Profile.DataTable || Profile.RowName.IsNone()
		|| !Profile.DataTable->FindRow<FWHLootTableRowStruct>(Profile.RowName, TEXT("EscortReward"), false)) return false;
	LootComponent->LootProfile = Profile;
	return true;
}

void AWHTreasureChest::OnRep_EscortRewardLocked()
{
	if (Mesh) Mesh->SetCollisionEnabled(bEscortRewardLocked ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
}
