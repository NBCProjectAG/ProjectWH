#include "WHSacrificeChest.h"
#include "WHSacrificeChestInteractionComponent.h"
#include "WHRoomSacrificeComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

AWHSacrificeChest::AWHSacrificeChest()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = .03f;
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);
	VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualRoot"));
	VisualRoot->SetupAttachment(SceneRoot);
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(VisualRoot);
	Mesh->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Mesh->SetRelativeLocation(FVector(0,0,40));
	Mesh->SetRelativeScale3D(FVector(1.4f,.9f,.8f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded()) Mesh->SetStaticMesh(Cube.Object);
	Interaction = CreateDefaultSubobject<UWHSacrificeChestInteractionComponent>(TEXT("Interaction"));
}

void AWHSacrificeChest::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHSacrificeChest, Ritual);
}

void AWHSacrificeChest::SetRitual(UWHRoomSacrificeComponent* InRitual)
{
	if (!HasAuthority() || Ritual) return;
	Ritual = InRitual;
	ForceNetUpdate();
}

void AWHSacrificeChest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Ritual) return;
	const float Duration = FMath::Max(.1f,Ritual->ChestTransitionDuration);
	float Sink = 0.f;
	if (Ritual->State == EWHSacrificeState::Running)
	{
		Sink = FMath::Clamp(Ritual->GetElapsedSeconds()/Duration,0.f,1.f);
	}
	else if (Ritual->State == EWHSacrificeState::Completing)
	{
		Sink = 1.f-FMath::Clamp((Ritual->GetElapsedSeconds()-Ritual->CompletionElapsed)/Duration,0.f,1.f);
	}
	VisualRoot->SetRelativeLocation(FVector(0,0,-Ritual->ChestSinkDepth*FMath::SmoothStep(0.f,1.f,Sink)));
	Mesh->SetVisibility(Sink < .995f, true);
	const bool Solid = Ritual->State == EWHSacrificeState::Waiting || Ritual->State == EWHSacrificeState::RewardReady;
	Mesh->SetCollisionEnabled(Solid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
}
