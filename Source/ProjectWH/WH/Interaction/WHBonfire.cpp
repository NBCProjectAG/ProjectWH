#include "WHBonfire.h"
#include "WHBonfireComponent.h"
#include "Components/StaticMeshComponent.h"
#include "LevelSequence.h"

AWHBonfire::AWHBonfire()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	// 캐릭터가 WorldDynamic 충돌체로 상호작용 대상을 찾는다
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	RootComponent = Mesh;

	BonfireComponent = CreateDefaultSubobject<UWHBonfireComponent>(TEXT("BonfireComponent"));
}

ULevelSequence* AWHBonfire::GetCutsceneSequence(EWHBonfireCutsceneType Type) const
{
	const TSoftObjectPtr<ULevelSequence>& Sequence = Type == EWHBonfireCutsceneType::Revive ? ReviveSequence : CollapseSequence;
	return Sequence.LoadSynchronous();
}
