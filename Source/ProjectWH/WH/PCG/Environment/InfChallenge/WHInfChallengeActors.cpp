#include "WHInfChallengeActors.h"
#include "WHRoomInfChallengeComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraComponent.h"
#include "UObject/ConstructorHelpers.h"

UWHInfCageInteractableComponent::UWHInfCageInteractableComponent()
{
	InteractionText = NSLOCTEXT("WHInf", "Examine", "감옥 살펴보기");
}
bool UWHInfCageInteractableComponent::CanInteract(const APawn* Pawn) const
{
	const auto* Cage = Cast<AWHInfChallengeCage>(GetOwner());
	const auto* Challenge = Cage ? Cage->FindChallenge() : nullptr;
	return Challenge && Challenge->CanInteract(Pawn);
}
void UWHInfCageInteractableComponent::Interact(APawn* Pawn)
{
	if (auto* Cage = Cast<AWHInfChallengeCage>(GetOwner()))
		if (auto* Challenge = Cage->FindChallenge()) Challenge->TryInteract(Pawn);
}

AWHInfChallengeCage::AWHInfChallengeCage()
{
	bReplicates = true;
	PrimaryActorTick.bCanEverTick = true;
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot")); SetRootComponent(SceneRoot);
	CageMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CageMesh")); CageMesh->SetupAttachment(SceneRoot); CageMesh->SetMobility(EComponentMobility::Movable);
	DoorHinge = CreateDefaultSubobject<USceneComponent>(TEXT("DoorHinge")); DoorHinge->SetupAttachment(SceneRoot);
	DoorHinge->SetRelativeLocation(FVector(-51.1f,145.5f,0));
	DoorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorMesh")); DoorMesh->SetupAttachment(DoorHinge); DoorMesh->SetMobility(EComponentMobility::Movable);
	InteractionBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBounds")); InteractionBounds->SetupAttachment(SceneRoot);
	InteractionBounds->InitBoxExtent(FVector(90,60,110)); InteractionBounds->SetRelativeLocation(FVector(0,195,110));
	InteractionBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly); InteractionBounds->SetCollisionObjectType(ECC_WorldDynamic); InteractionBounds->SetCollisionResponseToAllChannels(ECR_Overlap);
	Interaction = CreateDefaultSubobject<UWHInfCageInteractableComponent>(TEXT("Interaction"));
}
void AWHInfChallengeCage::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps); DOREPLIFETIME(AWHInfChallengeCage,bOpen); DOREPLIFETIME(AWHInfChallengeCage,bBroken);
}
void AWHInfChallengeCage::BeginPlay() { Super::BeginPlay(); OnRep_Door(); }
UWHRoomInfChallengeComponent* AWHInfChallengeCage::FindChallenge() const
{
	AActor* Parent = GetParentActor() ? GetParentActor() : GetOwner();
	return Parent ? Parent->FindComponentByClass<UWHRoomInfChallengeComponent>() : nullptr;
}
void AWHInfChallengeCage::OpenForReward(bool bBreak)
{
	if (!HasAuthority() || bOpen) return;
	bOpen = true; bBroken = bBreak && BrokenMesh; OnRep_Door(); ForceNetUpdate();
}
void AWHInfChallengeCage::OnRep_Door()
{
	if (bDoorVisualInitialized && bOpen && !bPreviousOpen && GetNetMode()!=NM_DedicatedServer && DoorOpenSound)
		UGameplayStatics::PlaySoundAtLocation(this,DoorOpenSound,GetActorLocation());
	bPreviousOpen=bOpen; bDoorVisualInitialized=true;
	if (bBroken && BrokenMesh) { CageMesh->SetStaticMesh(BrokenMesh); DoorMesh->SetHiddenInGame(true); DoorMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
}
void AWHInfChallengeCage::Tick(float Delta)
{
	Super::Tick(Delta);
	CurrentAngle = FMath::FInterpConstantTo(CurrentAngle,bOpen?OpenAngle:0.f,Delta,DoorSpeed);
	DoorHinge->SetRelativeRotation(FRotator(0,CurrentAngle,0));
}

UWHInfChestLootComponent::UWHInfChestLootComponent()
{
	bLootableFromStart=false; AutoLootRadius=0.f; bUseRunSeed=true;
	InteractionText=NSLOCTEXT("WHInf","Reward","보상 획득");
}
bool UWHInfChestLootComponent::CanInteract(const APawn* Pawn) const
{
	const auto* Chest=Cast<AWHInfChallengeChest>(GetOwner());
	return Chest && Chest->IsEligible(Pawn) && Super::CanInteract(Pawn);
}
void UWHInfChestLootComponent::Interact(APawn* Pawn)
{
	if (!GetOwner()->HasAuthority() || !CanInteract(Pawn)) return;
	if (auto* Chest=Cast<AWHInfChallengeChest>(GetOwner())) Chest->MarkOpened(Pawn->GetPlayerState());
	Super::Interact(Pawn);
}
AWHInfChallengeChest::AWHInfChallengeChest()
{
	bReplicates=true; PrimaryActorTick.bCanEverTick=true; PrimaryActorTick.TickInterval=.15f;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot")));
	Mesh=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh")); Mesh->SetupAttachment(RootComponent); Mesh->SetMobility(EComponentMobility::Movable);
	Lid=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lid")); Lid->SetupAttachment(RootComponent); Lid->SetMobility(EComponentMobility::Movable); Lid->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube"));
	if (Cube.Succeeded()) { Mesh->SetStaticMesh(Cube.Object); Lid->SetStaticMesh(Cube.Object); }
	Mesh->SetRelativeScale3D(FVector(1.25f,.8f,.55f)); Mesh->SetRelativeLocation(FVector(0,0,28));
	Lid->SetRelativeScale3D(FVector(1.3f,.85f,.16f)); Lid->SetRelativeLocation(FVector(0,0,64));
	InteractionBounds=CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBounds")); InteractionBounds->SetupAttachment(RootComponent);
	InteractionBounds->SetRelativeLocation(FVector(0,0,55)); InteractionBounds->InitBoxExtent(FVector(90,80,65));
	InteractionBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly); InteractionBounds->SetCollisionObjectType(ECC_WorldDynamic); InteractionBounds->SetCollisionResponseToAllChannels(ECR_Overlap);
	Loot=CreateDefaultSubobject<UWHInfChestLootComponent>(TEXT("Loot"));
}
void AWHInfChallengeChest::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps); DOREPLIFETIME(AWHInfChallengeChest,OpenedPlayers); DOREPLIFETIME(AWHInfChallengeChest,EligiblePlayers); DOREPLIFETIME(AWHInfChallengeChest,RewardGrade);
}
bool AWHInfChallengeChest::ActivateReward(const FDataTableRowHandle& Profile,FName Grade)
{
	if (!HasAuthority() || !Loot->ActivateLootFromProfile(Profile)) return false;
	RewardGrade=Grade; OnRep_Visual(); ForceNetUpdate(); return true;
}
bool AWHInfChallengeChest::IsEligible(const APawn* Pawn) const
{
	return Pawn && EligiblePlayers.Contains(Pawn->GetPlayerState()) && !RewardGrade.IsNone();
}
void AWHInfChallengeChest::MarkOpened(APlayerState* Player)
{
	if (!HasAuthority() || !Player || OpenedPlayers.Contains(Player)) return;
	OpenedPlayers.Add(Player); OnRep_Visual(); ForceNetUpdate();
}
void AWHInfChallengeChest::OnRep_Visual()
{
	if (GetNetMode()==NM_DedicatedServer) return;
	bool bOpened=false;
	for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
		if (It->Get() && It->Get()->IsLocalController() && OpenedPlayers.Contains(It->Get()->PlayerState)) bOpened=true;
	if (bOpened!=bLocalOpened) { bLocalOpened=bOpened; OnLocalOpenedChanged(bOpened); }
	Lid->SetRelativeRotation(FRotator(bOpened?-65.f:0.f,0,0));
	if (LocalGrade!=RewardGrade)
	{
		LocalGrade=RewardGrade;
		if (RewardEffect) { RewardEffect->DestroyComponent(); RewardEffect=nullptr; }
		if (!RewardGrade.IsNone())
		{
			OnRewardReady(RewardGrade);
			if (auto* Effect=GradeEffects.Find(RewardGrade); Effect && *Effect)
				RewardEffect=UNiagaraFunctionLibrary::SpawnSystemAttached(*Effect,RootComponent,NAME_None,FVector(0,0,80),FRotator::ZeroRotator,EAttachLocation::KeepRelativeOffset,false);
		}
	}
	if (RewardEffect) RewardEffect->SetVisibility(!bOpened,true);
}
void AWHInfChallengeChest::Tick(float Delta) { Super::Tick(Delta); OnRep_Visual(); }
