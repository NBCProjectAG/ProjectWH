#include "WHGoblinCage.h"

#include "WHGoblinCageInteractableComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Net/UnrealNetwork.h"

AWHGoblinCage::AWHGoblinCage()
{
	bReplicates = true;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false; // 문이 움직일 때만 켠다

	CageMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CageMesh"));
	CageMesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	SetRootComponent(CageMesh);

	DoorHinge = CreateDefaultSubobject<USceneComponent>(TEXT("DoorHinge"));
	DoorHinge->SetupAttachment(CageMesh);
	DoorHinge->SetRelativeLocation(FVector(-51.1f, 145.5f, 0.f)); // SM_GoblinCage_Door 기준점 위치

	DoorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorMesh"));
	DoorMesh->SetupAttachment(DoorHinge);
	DoorMesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	DoorMesh->SetMobility(EComponentMobility::Movable);

	// 상호작용은 WorldDynamic 오버랩으로 찾으므로 문 앞에 감지 상자를 둔다 (막지는 않는다)
	InteractionBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBounds"));
	InteractionBounds->SetupAttachment(CageMesh);
	InteractionBounds->SetRelativeLocation(FVector(0.f, 190.f, 110.f));
	InteractionBounds->InitBoxExtent(FVector(80.f, 50.f, 100.f));
	InteractionBounds->SetCollisionProfileName(UCollisionProfile::DefaultProjectile_ProfileName);
	InteractionBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionBounds->SetCollisionObjectType(ECC_WorldDynamic);
	InteractionBounds->SetCollisionResponseToAllChannels(ECR_Overlap);
	InteractionBounds->SetGenerateOverlapEvents(false);

	InteractableComponent = CreateDefaultSubobject<UWHGoblinCageInteractableComponent>(TEXT("Interactable"));
}

void AWHGoblinCage::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHGoblinCage, bOpen);
	DOREPLIFETIME(AWHGoblinCage, bLocked);
}

void AWHGoblinCage::BeginPlay()
{
	Super::BeginPlay();
	// 시작 상태는 보간 없이 바로 맞춘다
	CurrentAngle = bOpen ? OpenAngle : 0.f;
	DoorHinge->SetRelativeRotation(FRotator(0.f, CurrentAngle, 0.f));
	InteractableComponent->RefreshText(bOpen);
}

#if WITH_EDITOR
void AWHGoblinCage::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	// 에디터에서 bOpen/OpenAngle을 바꾸면 배치된 모습도 바로 바뀐다
	CurrentAngle = bOpen ? OpenAngle : 0.f;
	DoorHinge->SetRelativeRotation(FRotator(0.f, CurrentAngle, 0.f));
}
#endif

void AWHGoblinCage::SetOpen(bool bInOpen)
{
	if (!HasAuthority() || bOpen == bInOpen) return;
	bOpen = bInOpen;
	OnRep_Open(); // 서버(리슨 호스트 포함)도 같은 경로로 문을 움직인다
	ForceNetUpdate();
}

void AWHGoblinCage::SetLocked(bool bInLocked)
{
	if (!HasAuthority()) return;
	bLocked = bInLocked;
	ForceNetUpdate();
}

void AWHGoblinCage::ToggleByInteraction(APawn* InteractingPawn)
{
	if (!HasAuthority() || bLocked || !InteractingPawn) return;
	SetOpen(!bOpen);
}

void AWHGoblinCage::OnRep_Open()
{
	InteractableComponent->RefreshText(bOpen);
	StartDoorMove();
	OnDoorStateChanged(bOpen);
}

void AWHGoblinCage::StartDoorMove()
{
	SetActorTickEnabled(true);
}

void AWHGoblinCage::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Target = bOpen ? OpenAngle : 0.f;
	CurrentAngle = FMath::FInterpConstantTo(CurrentAngle, Target, DeltaSeconds, DoorSpeed);
	DoorHinge->SetRelativeRotation(FRotator(0.f, CurrentAngle, 0.f));
	if (FMath::IsNearlyEqual(CurrentAngle, Target)) SetActorTickEnabled(false);
}
