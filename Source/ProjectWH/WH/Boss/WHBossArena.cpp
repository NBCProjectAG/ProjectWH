#include "WHBossArena.h"

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "WH/Characters/WHCharacter.h"

AWHBossArena::AWHBossArena()
{
	PrimaryActorTick.bCanEverTick = false;

	AreaBox = CreateDefaultSubobject<UBoxComponent>(TEXT("AreaBox"));
	SetRootComponent(AreaBox);

	AreaBox->InitBoxExtent(FVector(1500.f, 1500.f, 500.f));
	AreaBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	AreaBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	AreaBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	AreaBox->SetGenerateOverlapEvents(true);
}

void AWHBossArena::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority() == false)
	{
		return;
	}

	AreaBox->OnComponentBeginOverlap.AddUniqueDynamic(this, &ThisClass::HandleBeginOverlap);
	AreaBox->OnComponentEndOverlap.AddUniqueDynamic(this, &ThisClass::HandleEndOverlap);

	RefreshOverlappingPlayers();
	OnPlayersChanged.Broadcast();
}

void AWHBossArena::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	AreaBox->OnComponentBeginOverlap.RemoveDynamic(this, &ThisClass::HandleBeginOverlap);
	AreaBox->OnComponentEndOverlap.RemoveDynamic(this, &ThisClass::HandleEndOverlap);

	PlayersInArea.Reset();
	OnPlayersChanged.Clear();

	Super::EndPlay(EndPlayReason);
}

void AWHBossArena::RefreshOverlappingPlayers()
{
	if (HasAuthority() == false)
	{
		return;
	}

	PlayersInArea.Reset();

	TArray<UPrimitiveComponent*> Components;
	AreaBox->GetOverlappingComponents(Components);

	for (UPrimitiveComponent* Component : Components)
	{
		AWHCharacter* Player = Component
			? Cast<AWHCharacter>(Component->GetOwner())
			: nullptr;

		// 메시나 무기 대신 플레이어 캡슐만 감지
		if (IsValid(Player) == true
			&& Component == Player->GetCapsuleComponent())
		{
			PlayersInArea.Add(TWeakObjectPtr<AWHCharacter>(Player));
		}
	}
}

bool AWHBossArena::ContainsPlayer(
	const AWHCharacter* Player) const
{
	return HasAuthority() == true
		&& IsValid(Player) == true
		&& AreaBox->IsOverlappingComponent(Player->GetCapsuleComponent());
}

void AWHBossArena::GetAlivePlayers(TArray<AWHCharacter*>& OutPlayers) const
{
	OutPlayers.Reset();

	if (HasAuthority() == false)
	{
		return;
	}

	for (const TWeakObjectPtr<AWHCharacter>& Entry : PlayersInArea)
	{
		AWHCharacter* Player = Entry.Get();

		if (IsValid(Player) == true
			&& Player->IsPlayerControlled() == true
			&& Player->IsDead() == false
			&& ContainsPlayer(Player) == true)
		{
			OutPlayers.Add(Player);
		}
	}
}

void AWHBossArena::HandleBeginOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	AWHCharacter* Player = Cast<AWHCharacter>(OtherActor);
	if (IsValid(Player) == false)
	{
		return;
	}
	
	if (HasAuthority() == false
		|| OtherComp != Player->GetCapsuleComponent())
	{
		return;
	}

	const TWeakObjectPtr<AWHCharacter> Entry(Player);

	if (PlayersInArea.Contains(Entry) == false)
	{
		PlayersInArea.Add(Entry);
		OnPlayersChanged.Broadcast();
	}
}

void AWHBossArena::HandleEndOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex)
{
	AWHCharacter* Player = Cast<AWHCharacter>(OtherActor);
	if (IsValid(Player) == false)
	{
		return;
	}
	
	if (HasAuthority() == false
		|| OtherComp != Player->GetCapsuleComponent())
	{
		return;
	}

	if (PlayersInArea.Remove(TWeakObjectPtr<AWHCharacter>(Player)) > 0)
	{
		OnPlayersChanged.Broadcast();
	}
}