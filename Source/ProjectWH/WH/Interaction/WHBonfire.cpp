#include "WHBonfire.h"
#include "WHBonfireComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "WH/Core/WHGameMode.h"
#include "LevelSequence.h"

AWHBonfire::AWHBonfire()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	// 캐릭터가 WorldDynamic 충돌체로 상호작용 대상을 찾는다
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	RootComponent = Mesh;

	// 상호작용 탐색(Pawn/WorldDynamic/PhysicsBody)에 안 걸리게 WorldStatic으로, 폰만 오버랩
	RoomTrigger = CreateDefaultSubobject<UBoxComponent>(TEXT("RoomTrigger"));
	RoomTrigger->SetupAttachment(Mesh);
	RoomTrigger->SetBoxExtent(FVector(800.0f, 800.0f, 300.0f));
	RoomTrigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	RoomTrigger->SetCollisionObjectType(ECC_WorldStatic);
	RoomTrigger->SetCollisionResponseToAllChannels(ECR_Ignore);
	RoomTrigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);

	BonfireComponent = CreateDefaultSubobject<UWHBonfireComponent>(TEXT("BonfireComponent"));
}

void AWHBonfire::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority() && BonfireComponent->GetBonfireType() == EWHBonfireType::Rest)
	{
		RoomTrigger->OnComponentBeginOverlap.AddDynamic(this, &AWHBonfire::OnRoomTriggerBeginOverlap);
	}
}

void AWHBonfire::OnRoomTriggerBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	const APawn* Pawn = Cast<APawn>(OtherActor);
	AWHGameMode* GameMode = GetWorld()->GetAuthGameMode<AWHGameMode>();
	if (Pawn && Pawn->GetPlayerState() && GameMode)
	{
		GameMode->NotifyBonfireRoomEntered(Pawn->GetPlayerState(), this);
	}
}

ULevelSequence* AWHBonfire::GetCutsceneSequence(EWHBonfireCutsceneType Type) const
{
	const TSoftObjectPtr<ULevelSequence>& Sequence = Type == EWHBonfireCutsceneType::Revive ? ReviveSequence : CollapseSequence;
	return Sequence.LoadSynchronous();
}
