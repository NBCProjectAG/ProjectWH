#include "WHTreasureChest.h"
#include "WHLootComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"

AWHTreasureChest::AWHTreasureChest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	bReplicates = true;

	// 캐릭터가 WorldDynamic 충돌체로 상호작용 대상을 찾는다
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	RootComponent = Mesh;
	LidHinge = CreateDefaultSubobject<USceneComponent>(TEXT("LidHinge"));
	LidHinge->SetupAttachment(Mesh);
	LidHinge->SetMobility(EComponentMobility::Movable);
	LidHinge->SetRelativeLocation(FVector(0.f, -30.f, 38.f));
	LidMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LidMesh"));
	LidMesh->SetupAttachment(LidHinge);
	LidMesh->SetMobility(EComponentMobility::Movable);
	LidMesh->SetRelativeLocation(FVector(0.f, 30.f, -38.f));
	LidMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	LootComponent = CreateDefaultSubobject<UWHLootComponent>(TEXT("LootComponent"));
	LootComponent->bLootableFromStart = true;
	LootComponent->AutoLootRadius = 0.0f;
	LootComponent->bUseRunSeed = true;
	LootComponent->InteractionText = NSLOCTEXT("WHChest", "Open", "열기");
}

void AWHTreasureChest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!LidMesh || !LidMesh->GetStaticMesh())
	{
		SetActorTickEnabled(false);
		return;
	}
	CurrentLidAngle = FMath::FInterpConstantTo(CurrentLidAngle, LidOpenAngle, DeltaSeconds, LidOpenSpeed);
	LidHinge->SetRelativeRotation(FRotator(0.f, 0.f, CurrentLidAngle));
	if (FMath::IsNearlyEqual(CurrentLidAngle, LidOpenAngle))
	{
		SetActorTickEnabled(false);
	}
}

UStaticMesh* AWHTreasureChest::GetBaseMeshAsset() const
{
	return Mesh ? Mesh->GetStaticMesh() : nullptr;
}

UStaticMesh* AWHTreasureChest::GetLidMeshAsset() const
{
	return LidMesh ? LidMesh->GetStaticMesh() : nullptr;
}

void AWHTreasureChest::ConfigureHingedVisuals(UStaticMesh* BaseMeshAsset, UStaticMesh* LidMeshAsset)
{
	if (!HasAuthority()) return;
	ReplicatedBaseMesh = BaseMeshAsset;
	ReplicatedLidMesh = LidMeshAsset;
	OnRep_HingedVisuals();
	ForceNetUpdate();
}

void AWHTreasureChest::OnRep_HingedVisuals()
{
	if (Mesh && ReplicatedBaseMesh) Mesh->SetStaticMesh(ReplicatedBaseMesh);
	if (LidMesh) LidMesh->SetStaticMesh(ReplicatedLidMesh);
	if (bOpened && LidMesh && LidMesh->GetStaticMesh()) SetActorTickEnabled(true);
}

void AWHTreasureChest::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, bEscortRewardLocked);
	DOREPLIFETIME(ThisClass, bOpened);
	DOREPLIFETIME(ThisClass, ReplicatedBaseMesh);
	DOREPLIFETIME(ThisClass, ReplicatedLidMesh);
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
	if (bOpened)
	{
		OnChestOpened();
		if (LidMesh && LidMesh->GetStaticMesh()) SetActorTickEnabled(true);
	}

	// 이미 열린 상자가 나중에 복제돼 올 때(BeginPlay 전)는 소리를 내지 않는다
	if (bOpened && OpenSound && HasActorBegunPlay() && GetNetMode() != NM_DedicatedServer)
	{
		UGameplayStatics::PlaySoundAtLocation(this, OpenSound, GetActorLocation(), 1.f, 1.f, 0.f, OpenSoundAttenuation);
	}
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
