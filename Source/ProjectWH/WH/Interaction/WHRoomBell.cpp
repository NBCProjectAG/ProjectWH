#include "WHRoomBell.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr float RingDuration = 2.8f;

float DampedSwing(float Time)
{
	const float Progress = FMath::Clamp(Time / RingDuration, 0.f, 1.f);
	return FMath::Sin(2.f * PI * 1.35f * Time) * FMath::Square(1.f - Progress);
}

FQuat Roll(float Degrees)
{
	return FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Degrees));
}
}

AWHRoomBell::AWHRoomBell()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.bAllowTickOnDedicatedServer = false;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> FrameAsset(
		TEXT("/Game/WH/Maps/Dungeon/Props/BellRoom/Meshes/SM_BellRoom_Frame.SM_BellRoom_Frame"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BellAsset(
		TEXT("/Game/WH/Maps/Dungeon/Props/BellRoom/Meshes/SM_BellRoom_Bell.SM_BellRoom_Bell"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ClapperAsset(
		TEXT("/Game/WH/Maps/Dungeon/Props/BellRoom/Meshes/SM_BellRoom_Clapper.SM_BellRoom_Clapper"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> RopeAsset(
		TEXT("/Game/WH/Maps/Dungeon/Props/BellRoom/Meshes/SM_BellRoom_Rope.SM_BellRoom_Rope"));

	Mesh->SetStaticMesh(FrameAsset.Object);
	Mesh->SetRelativeLocation(FVector(0.f, 0.f, -50.f));
	Mesh->SetRelativeScale3D(FVector::OneVector);
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);

	BellBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BellBody"));
	BellBody->SetupAttachment(Mesh);
	BellBody->SetRelativeLocation(FVector(0.f, 0.f, 218.5f));
	BellBody->SetStaticMesh(BellAsset.Object);
	BellBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BellBody->SetMobility(EComponentMobility::Movable);

	Clapper = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Clapper"));
	Clapper->SetupAttachment(BellBody);
	Clapper->SetRelativeLocation(FVector(0.f, 0.f, -37.5f));
	Clapper->SetStaticMesh(ClapperAsset.Object);
	Clapper->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Clapper->SetMobility(EComponentMobility::Movable);

	Rope = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Rope"));
	Rope->SetupAttachment(BellBody);
	Rope->SetRelativeLocation(FVector(65.3f, 0.f, 0.f));
	Rope->SetStaticMesh(RopeAsset.Object);
	Rope->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Rope->SetMobility(EComponentMobility::Movable);
}

void AWHRoomBell::BeginPlay()
{
	Super::BeginPlay();
	BellRestRotation = BellBody->GetRelativeRotation().Quaternion();
	ClapperRestRotation = Clapper->GetRelativeRotation().Quaternion();
	RopeRestRotation = Rope->GetRelativeRotation().Quaternion();
	RopeRestScale = Rope->GetRelativeScale3D();
	if (RingStartTime >= 0.0)
	{
		UpdateRingPose();
	}
}

void AWHRoomBell::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ThisClass, RingStartTime);
}

void AWHRoomBell::OnChoiceUsed()
{
	RingStartTime = GetSynchronizedTime();
	UpdateRingPose();
	PlayRingSound();
	ForceNetUpdate();
}

void AWHRoomBell::OnRep_RingStartTime()
{
	// 이미 울린 종이 나중에 복제돼 올 때(BeginPlay 전)는 소리를 내지 않는다
	if (HasActorBegunPlay())
	{
		UpdateRingPose();
		PlayRingSound();
	}
}

void AWHRoomBell::PlayRingSound() const
{
	if (!RingSound || RingStartTime < 0.0 || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	// 울림이 끝난 뒤 늦게 관련성이 생긴 경우에는 재생하지 않는다
	if (GetSynchronizedTime() - RingStartTime >= RingDuration)
	{
		return;
	}

	UGameplayStatics::PlaySoundAtLocation(this, RingSound, BellBody->GetComponentLocation(),
		1.f, 1.f, 0.f, RingSoundAttenuation);
}

void AWHRoomBell::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateRingPose();
}

double AWHRoomBell::GetSynchronizedTime() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World->GetGameState();
	return GameState ? GameState->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
}

void AWHRoomBell::UpdateRingPose()
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	const float Time = static_cast<float>(GetSynchronizedTime() - RingStartTime);
	if (Time >= RingDuration)
	{
		BellBody->SetRelativeRotation(BellRestRotation);
		Clapper->SetRelativeRotation(ClapperRestRotation);
		Rope->SetRelativeRotation(RopeRestRotation);
		Rope->SetRelativeScale3D(RopeRestScale);
		SetActorTickEnabled(false);
		return;
	}

	const float Elapsed = FMath::Max(0.f, Time);
	const float BellAngle = 17.f * DampedSwing(FMath::Max(0.f, Elapsed - 0.08f));
	const float ClapperAngle = 12.f * DampedSwing(FMath::Max(0.f, Elapsed - 0.20f));
	const float Pull = FMath::SmoothStep(0.f, 0.16f, Elapsed)
		* (1.f - FMath::SmoothStep(0.16f, 0.49f, Elapsed));
	const float RopeAngle = 5.f * Pull + 4.f * DampedSwing(FMath::Max(0.f, Elapsed - 0.33f));

	BellBody->SetRelativeRotation(BellRestRotation * Roll(BellAngle));
	Clapper->SetRelativeRotation(ClapperRestRotation * Roll(ClapperAngle - BellAngle));
	Rope->SetRelativeRotation(RopeRestRotation * Roll(RopeAngle - BellAngle));
	Rope->SetRelativeScale3D(RopeRestScale * FVector(1.f, 1.f, 1.f + 0.075f * Pull));
	SetActorTickEnabled(true);
}
