#include "WHPartyBoard.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "WH/Core/WHPlayerController.h"

UWHPartyBoardComponent::UWHPartyBoardComponent()
{
	InteractionText = NSLOCTEXT("WHParty", "OpenPartyBoard", "탑 등반 시작");
}

void UWHPartyBoardComponent::Interact(APawn* Instigator)
{
	if (AWHPlayerController* PC = Instigator ? Cast<AWHPlayerController>(Instigator->GetController()) : nullptr)
	{
		PC->Client_OpenPartyBoard();
	}
}

AWHPartyBoard::AWHPartyBoard()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	// 캐릭터가 WorldDynamic 충돌체로 상호작용 대상을 찾는다
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->InitBoxExtent(FVector(50.0f, 50.0f, 100.0f));
	Box->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	RootComponent = Box;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Box);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	PartyBoardComponent = CreateDefaultSubobject<UWHPartyBoardComponent>(TEXT("PartyBoardComponent"));
}
