#include "Connectors/DungeonPortal.h"
#include "Components/BoxComponent.h"
#include "Net/UnrealNetwork.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"

ADungeonPortal::ADungeonPortal()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	TriggerVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerVolume"));
	SetRootComponent(TriggerVolume);
	TriggerVolume->SetBoxExtent(FVector(100.f, 100.f, 150.f));
	TriggerVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TriggerVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	TriggerVolume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
}

void ADungeonPortal::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyActiveState();
}

void ADungeonPortal::BeginPlay()
{
	Super::BeginPlay();
	ApplyActiveState();
	// 처음부터 활성 상태로 놓인 포탈도 같은 무장 조건을 거친다.
	if (HasAuthority() && bActive)
	{
		ActivatedAt = GetWorld()->GetTimeSeconds();
		GetWorldTimerManager().SetTimer(ArmTimer, this, &ADungeonPortal::TryArm, .2f, true);
	}
}

void ADungeonPortal::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADungeonPortal, TargetNodeId);
	DOREPLIFETIME(ADungeonPortal, bActive);
}

void ADungeonPortal::SetActive(bool bInActive)
{
	if (HasAuthority() && bActive != bInActive)
	{
		bActive = bInActive;
		bArmed = false;
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(ArmTimer);
			ActivatedAt = World->GetTimeSeconds();
		}
		OnRep_Active();
		if (bActive)
		{
			TryArm();
			if (!bArmed && GetWorld())
			{
				GetWorld()->GetTimerManager().SetTimer(ArmTimer, this, &ADungeonPortal::TryArm, .2f, true);
			}
		}
	}
}

bool ADungeonPortal::IsArmed() const
{
	return bActive && bArmed;
}

bool ADungeonPortal::HasPawnOnPad() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	// 감지가 꺼진 동안에는 겹침 정보가 없으므로 발판 크기로 직접 조회한다.
	TArray<FOverlapResult> Overlaps;
	FCollisionObjectQueryParams Objects(ECC_Pawn);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DungeonPortalArm), false, this);
	World->OverlapMultiByObjectType(Overlaps, TriggerVolume->GetComponentLocation(), TriggerVolume->GetComponentQuat(),
		Objects, TriggerVolume->GetCollisionShape(), Params);
	for (const FOverlapResult& Overlap : Overlaps)
	{
		if (Cast<APawn>(Overlap.GetActor()))
		{
			return true;
		}
	}
	return false;
}

void ADungeonPortal::TryArm()
{
	const UWorld* World = GetWorld();
	if (!HasAuthority() || !bActive || bArmed || !World)
	{
		return;
	}
	if (World->GetTimeSeconds() - ActivatedAt < ArmDelay || HasPawnOnPad())
	{
		return;
	}
	bArmed = true;
	GetWorldTimerManager().ClearTimer(ArmTimer);
	ApplyActiveState();
}

void ADungeonPortal::OnRep_Active()
{
	ApplyActiveState();
	OnActivationChanged(bActive);
}

void ADungeonPortal::ApplyActiveState()
{
	SetActorHiddenInGame(!bActive);
	// 포탈은 바로 보이지만, 이동 판정은 서버에서 무장된 뒤에만 켠다. 클라이언트는 이동 판정을 하지 않는다.
	const bool bDetect = bActive && (bArmed || !HasAuthority());
	TriggerVolume->SetCollisionEnabled(bDetect ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}
