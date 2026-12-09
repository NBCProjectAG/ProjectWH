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
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundAttenuation.h"
#include "UObject/ConstructorHelpers.h"
#include "WH/Interaction/WHChestGlowComponent.h"

namespace
{
	// AWHTreasureChest의 열림 연출과 같은 값
	constexpr float InfChestOpenGlowDuration = 1.35f;
	const FName InfChestOpenGlowAgeParameter(TEXT("OpenAge"));
}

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
	// 일반 보물상자(BP_WHTreasureChest)와 같은 메시·뒷모서리 힌지 구성
	LidHinge=CreateDefaultSubobject<USceneComponent>(TEXT("LidHinge")); LidHinge->SetupAttachment(Mesh); LidHinge->SetMobility(EComponentMobility::Movable);
	LidHinge->SetRelativeLocation(FVector(0,-30,38));
	Lid=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lid")); Lid->SetupAttachment(LidHinge); Lid->SetMobility(EComponentMobility::Movable); Lid->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Lid->SetRelativeLocation(FVector(0,30,-38));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ChestBase(TEXT("/Game/Dungeon_Modular_V1/Meshes/SM_Chest_01.SM_Chest_01"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ChestLid(TEXT("/Game/Dungeon_Modular_V1/Meshes/SM_Chest_01_Top.SM_Chest_01_Top"));
	if (ChestBase.Succeeded()) Mesh->SetStaticMesh(ChestBase.Object);
	if (ChestLid.Succeeded()) Lid->SetStaticMesh(ChestLid.Object);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> GlowPlane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> GlowMaterial(TEXT("/Game/WH/Interaction/TreasureChest/M_WHTreasureChest_OpenGlow.M_WHTreasureChest_OpenGlow"));
	static ConstructorHelpers::FObjectFinder<USoundBase> OpenSoundAsset(TEXT("/Game/Fab/Free_Sounds_Pack/cue/Door_Close_4-1_Cue.Door_Close_4-1_Cue"));
	static ConstructorHelpers::FObjectFinder<USoundAttenuation> OpenAttenuationAsset(TEXT("/Game/WH/Audio/Environment/ATT_WHChestOpen.ATT_WHChestOpen"));
	OpenGlowPlane=GlowPlane.Object; OpenGlowMaterial=GlowMaterial.Object; OpenSound=OpenSoundAsset.Object; OpenSoundAttenuation=OpenAttenuationAsset.Object;
	InteractionBounds=CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBounds")); InteractionBounds->SetupAttachment(RootComponent);
	InteractionBounds->SetRelativeLocation(FVector(0,0,55)); InteractionBounds->InitBoxExtent(FVector(90,80,65));
	InteractionBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly); InteractionBounds->SetCollisionObjectType(ECC_WorldDynamic); InteractionBounds->SetCollisionResponseToAllChannels(ECR_Overlap);
	Loot=CreateDefaultSubobject<UWHInfChestLootComponent>(TEXT("Loot"));
	Glow=CreateDefaultSubobject<UWHChestGlowComponent>(TEXT("Glow"));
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
	if (bOpened!=bLocalOpened)
	{
		bLocalOpened=bOpened; OnLocalOpenedChanged(bOpened);
		SetActorTickInterval(0.f); // 뚜껑 회전을 다음 프레임부터 바로 시작
		if (bOpened && HasActorBegunPlay()) PlayOpenEffects();
	}
	// 이미 열린 채로 들어온 경우(BeginPlay 전)는 바로 맞추고, 그 외에는 Tick에서 일반 상자처럼 천천히 연다
	if (!HasActorBegunPlay()) { CurrentLidAngle=bOpened?LidOpenAngle:0.f; LidHinge->SetRelativeRotation(FRotator(0,0,CurrentLidAngle)); }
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
	// 보상이 준비됐고 내가 아직 안 연 상자만 빛난다(개인 몫이라 화면마다 다름)
	const bool bGlow=!bOpened && !RewardGrade.IsNone();
	if (HasActorBegunPlay() && bGlow!=bLocalGlow) { bLocalGlow=bGlow; Glow->SetIdleGlow(Mesh,Lid,bGlow); }
}
void AWHInfChallengeChest::Tick(float Delta)
{
	Super::Tick(Delta);
	if (GetNetMode()==NM_DedicatedServer) { OnRep_Visual(); return; }
	// 일반 보물상자(AWHTreasureChest)와 같은 등속 뚜껑 회전. 열림 판정(OnRep_Visual)보다 먼저 돌리고
	// 회전에 쓰는 시간은 한 프레임 분량으로 제한해, 열린 직후의 긴 Tick 간격(0.15초)만큼 뚜껑이 한 번에 튀지 않게 한다.
	CurrentLidAngle=FMath::FInterpConstantTo(CurrentLidAngle,bLocalOpened?LidOpenAngle:0.f,FMath::Min(Delta,1.f/30.f),LidOpenSpeed);
	LidHinge->SetRelativeRotation(FRotator(0,0,CurrentLidAngle));
	if (OpenGlowInstance) UpdateOpenGlow(Delta);
	OnRep_Visual();
	// 뚜껑이 움직이거나 연출 중에는 매 프레임, 그 외에는 원래 간격
	const bool bLidMoving=!FMath::IsNearlyEqual(CurrentLidAngle,bLocalOpened?LidOpenAngle:0.f);
	SetActorTickInterval((bLidMoving||OpenGlowInstance)?0.f:.15f);
}
void AWHInfChallengeChest::PlayOpenEffects()
{
	if (OpenSound) UGameplayStatics::PlaySoundAtLocation(this,OpenSound,GetActorLocation(),1.f,1.f,0.f,OpenSoundAttenuation);
	if (OpenGlowInstance || !OpenGlowMaterial || !OpenGlowPlane || !Mesh->GetStaticMesh()) return;
	constexpr double PlaneSize=100.0;
	const FBox Bounds=Mesh->GetStaticMesh()->GetBoundingBox();
	const FVector Size=Bounds.GetSize();
	const FVector Mouth(Bounds.GetCenter().X,Bounds.GetCenter().Y,Bounds.Max.Z);
	const double Width=1.1*FMath::Max(Size.X,Size.Y);
	const double Height=2.8*Size.Z;
	OpenGlowInstance=UMaterialInstanceDynamic::Create(OpenGlowMaterial,this);
	OpenGlowAge=0.f;
	for (const float Yaw : {0.f,60.f,120.f})
	{
		UStaticMeshComponent* Card=NewObject<UStaticMeshComponent>(this);
		Card->SetMobility(EComponentMobility::Movable); Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Card->SetGenerateOverlapEvents(false); Card->SetCanEverAffectNavigation(false); Card->SetCastShadow(false);
		Card->SetupAttachment(Mesh); Card->SetStaticMesh(OpenGlowPlane); Card->SetMaterial(0,OpenGlowInstance);
		Card->SetRelativeTransform(FTransform(FRotator(0.f,Yaw,-90.f),Mouth+FVector(0.f,0.f,Height*0.5-4.f),FVector(Width/PlaneSize,Height/PlaneSize,1.0)));
		Card->RegisterComponent(); OpenGlowCards.Add(Card);
	}
	OpenGlowLight=NewObject<UPointLightComponent>(this);
	OpenGlowLight->SetupAttachment(Mesh); OpenGlowLight->SetMobility(EComponentMobility::Movable);
	OpenGlowLight->SetRelativeLocation(Mouth+FVector(0.f,0.f,10.f));
	OpenGlowLight->SetLightColor(FLinearColor(1.f,0.59f,0.23f),false);
	OpenGlowLight->SetIntensityUnits(ELightUnits::Candelas); OpenGlowLight->SetIntensity(0.f); OpenGlowLight->SetAttenuationRadius(180.f);
	OpenGlowLight->RegisterComponent();
	SetActorTickInterval(0.f); // 연출 동안은 매 프레임 갱신
}
void AWHInfChallengeChest::UpdateOpenGlow(float Delta)
{
	OpenGlowAge+=Delta;
	if (OpenGlowAge<InfChestOpenGlowDuration)
	{
		OpenGlowInstance->SetScalarParameterValue(InfChestOpenGlowAgeParameter,OpenGlowAge);
		const float Rise=FMath::SmoothStep(0.f,0.16f,OpenGlowAge);
		const float Decay=1.f-FMath::SmoothStep(0.19f,InfChestOpenGlowDuration,OpenGlowAge);
		OpenGlowLight->SetIntensity(65.f*Rise*Decay);
		return;
	}
	for (UStaticMeshComponent* Card : OpenGlowCards) Card->DestroyComponent();
	OpenGlowCards.Reset();
	OpenGlowLight->DestroyComponent(); OpenGlowLight=nullptr; OpenGlowInstance=nullptr;
	SetActorTickInterval(.15f);
}
