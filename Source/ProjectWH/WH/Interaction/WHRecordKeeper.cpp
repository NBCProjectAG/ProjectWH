#include "WHRecordKeeper.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "WH/Core/WHPlayerController.h"

UWHRecordKeeperComponent::UWHRecordKeeperComponent()
{
	InteractionText = NSLOCTEXT("WHRecord", "OpenArchive", "기록 보관소");
}

void UWHRecordKeeperComponent::Interact(APawn* Instigator)
{
	if (AWHPlayerController* PC = Instigator ? Cast<AWHPlayerController>(Instigator->GetController()) : nullptr)
	{
		PC->Client_OpenRecordArchive(GetOwner());
	}
}

AWHRecordKeeper::AWHRecordKeeper()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	// 캐릭터가 Pawn/WorldDynamic 충돌체로 상호작용 대상을 찾는다 (AWHMerchant와 같은 구성)
	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->InitCapsuleSize(40.0f, 90.0f);
	Capsule->SetCollisionProfileName(UCollisionProfile::Pawn_ProfileName);
	RootComponent = Capsule;

	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Capsule);
	Mesh->SetRelativeLocation(FVector(0.0f, 0.0f, -90.0f));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	RecordKeeperComponent = CreateDefaultSubobject<UWHRecordKeeperComponent>(TEXT("RecordKeeperComponent"));
}
