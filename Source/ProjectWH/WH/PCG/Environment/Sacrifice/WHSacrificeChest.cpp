#include "WHSacrificeChest.h"
#include "WHSacrificeChestInteractionComponent.h"
#include "WHRoomSacrificeComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "WH/Interaction/WHChestGlowComponent.h"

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
	Mesh->SetReceivesDecals(false);
	Mesh->SetRelativeLocation(FVector(0,0,40));
	Mesh->SetRelativeScale3D(FVector(1.4f,.9f,.8f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BaseAsset(TEXT("/Game/WH/Maps/Dungeon/Blueprints/Content/Environment/Sacrifice/Meshes/SM_SacrificeChest_Base.SM_SacrificeChest_Base"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> LidAsset(TEXT("/Game/WH/Maps/Dungeon/Blueprints/Content/Environment/Sacrifice/Meshes/SM_SacrificeChest_Lid.SM_SacrificeChest_Lid"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> LidMaterialAsset(TEXT("/Game/WH/Maps/Dungeon/Blueprints/Content/Environment/Sacrifice/Materials/MI_SacrificeChestLid.MI_SacrificeChestLid"));
	if (BaseAsset.Succeeded()) ClosedBaseMesh = BaseAsset.Object;
	if (LidAsset.Succeeded()) ClosedLidMesh = LidAsset.Object;
	if (LidMaterialAsset.Succeeded()) LidMaterial = LidMaterialAsset.Object;
	LidHinge = CreateDefaultSubobject<USceneComponent>(TEXT("LidHinge"));
	LidHinge->SetupAttachment(Mesh);
	// The imported mesh faces +Y in Unreal: its rear edge is at -Y.
	LidHinge->SetRelativeLocation(FVector(0,-38,45));
	LidMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LidMesh"));
	LidMesh->SetupAttachment(LidHinge);
	LidMesh->SetRelativeLocation(FVector(0,38,-45));
	LidMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LidMesh->SetReceivesDecals(false);
	Interaction = CreateDefaultSubobject<UWHSacrificeChestInteractionComponent>(TEXT("Interaction"));
	Glow = CreateDefaultSubobject<UWHChestGlowComponent>(TEXT("Glow"));
}

void AWHSacrificeChest::BeginPlay()
{
	Super::BeginPlay();
	UpdateOpenedVisual();
}

void AWHSacrificeChest::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (ClosedBaseMesh) Mesh->SetStaticMesh(ClosedBaseMesh);
	if (ClosedLidMesh) LidMesh->SetStaticMesh(ClosedLidMesh);
	Mesh->SetReceivesDecals(false);
	LidMesh->SetReceivesDecals(false);
	LidMesh->SetMaterial(0,LidMaterial ? LidMaterial.Get() : Mesh->GetMaterial(0));
}

void AWHSacrificeChest::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWHSacrificeChest, Ritual);
	DOREPLIFETIME(AWHSacrificeChest, OpenedPlayers);
}

void AWHSacrificeChest::MarkOpened(APlayerState* Player)
{
	if (!HasAuthority() || !Player || OpenedPlayers.Contains(Player)) return;
	OpenedPlayers.Add(Player);
	UpdateOpenedVisual();
	ForceNetUpdate();
}

void AWHSacrificeChest::OnRep_OpenedPlayers()
{
	UpdateOpenedVisual();
}

void AWHSacrificeChest::UpdateOpenedVisual()
{
	if (!GetWorld() || GetNetMode()==NM_DedicatedServer) return;
	bool bOpened = false;
	for (FConstPlayerControllerIterator It=GetWorld()->GetPlayerControllerIterator();It;++It)
	{
		const APlayerController* PC=It->Get();
		if (PC && PC->IsLocalController() && OpenedPlayers.Contains(PC->PlayerState)) { bOpened=true;break; }
	}
	// 내가 아직 안 연 상자만 빛난다(개인 몫이라 화면마다 다름)
	const bool bGlow=!bOpened;
	if (HasActorBegunPlay() && bGlow!=bLocalGlow) { bLocalGlow=bGlow; Glow->SetIdleGlow(Mesh,LidMesh,bGlow); }
	if (bOpened==bLocalOpened) return;
	bLocalOpened=bOpened;
	OnLocalOpenedChanged(bOpened);
	if (bOpened && HasActorBegunPlay()) Glow->PlayOpenBurst(Mesh);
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
	UpdateOpenedVisual();
	CurrentLidAngle=FMath::FInterpConstantTo(CurrentLidAngle,bLocalOpened?LidOpenAngle:0.f,DeltaSeconds,FMath::Max(1.f,LidOpenSpeed));
	LidHinge->SetRelativeRotation(FRotator(0,0,CurrentLidAngle));
}
