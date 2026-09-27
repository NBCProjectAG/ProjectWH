#include "WHMerchant.h"
#include "WHMerchantComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"

AWHMerchant::AWHMerchant()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	// 캐릭터가 Pawn/WorldDynamic 충돌체로 상호작용 대상을 찾는다
	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->InitCapsuleSize(40.0f, 90.0f);
	Capsule->SetCollisionProfileName(UCollisionProfile::Pawn_ProfileName);
	RootComponent = Capsule;

	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Capsule);
	Mesh->SetRelativeLocation(FVector(0.0f, 0.0f, -90.0f));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	MerchantComponent = CreateDefaultSubobject<UWHMerchantComponent>(TEXT("MerchantComponent"));
}
