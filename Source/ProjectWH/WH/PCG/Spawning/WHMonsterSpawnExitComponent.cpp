#include "WHMonsterSpawnExitComponent.h"
#include "WH/PCG/WHRoomComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Characters/WHCharacter.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DungeonContentZoneComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "NavigationSystem.h"
#include "Net/UnrealNetwork.h"

namespace
{
	float SpawnExitServerTime(const UObject* Context)
	{
		const UWorld* W=Context->GetWorld();
		const auto* GS=W?W->GetGameState():nullptr;
		return GS?GS->GetServerWorldTimeSeconds():(W?W->GetTimeSeconds():0.f);
	}
}

UWHMonsterSpawnEmergenceComponent::UWHMonsterSpawnEmergenceComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick=true;
	PrimaryComponentTick.bStartWithTickEnabled=false;
	PrimaryComponentTick.TickGroup=TG_PostPhysics;
}
void UWHMonsterSpawnEmergenceComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UWHMonsterSpawnEmergenceComponent,Motion);
}
void UWHMonsterSpawnEmergenceComponent::BeginPlay()
{
	Super::BeginPlay();
	OnRep_Motion();
}
void UWHMonsterSpawnEmergenceComponent::Initialize(const FVector& Start,const FVector& Mouth,const FVector& End,float Duration)
{
	check(GetOwner()->HasAuthority());
	Motion.Start=Start; Motion.Mouth=Mouth; Motion.End=End; Motion.Duration=FMath::Max(.1f,Duration);
	Motion.ServerStart=SpawnExitServerTime(this); Motion.bStarted=true;
	StartLocal(); GetOwner()->ForceNetUpdate();
}
void UWHMonsterSpawnEmergenceComponent::StartLocal()
{
	if (bLocalEmerging) return;
	auto* Monster=Cast<AWHMonsterCharacterBase>(GetOwner()); if (!Monster) return;
	bLocalEmerging=true;
	Monster->SetReplicateMovement(false);
	Monster->SetActorEnableCollision(false);
	Monster->GetCharacterMovement()->DisableMovement();
	if (Monster->HasAuthority()) if (auto* AI=Cast<AAIController>(Monster->GetController()))
	{
		AI->StopMovement(); PausedBrain=AI->GetBrainComponent();
		if (PausedBrain.IsValid() && !PausedBrain->IsPaused()) { PausedBrain->PauseLogic(TEXT("Monster spawn exit")); bPausedByUs=true; }
	}
	SetComponentTickEnabled(true);
}
void UWHMonsterSpawnEmergenceComponent::FinishLocal()
{
	auto* Monster=Cast<AWHMonsterCharacterBase>(GetOwner()); if (!Monster || !bLocalEmerging) return;
	bLocalEmerging=false; SetComponentTickEnabled(false);
	Monster->SetReplicateMovement(true); Monster->SetActorEnableCollision(true);
	Monster->GetCharacterMovement()->Velocity=FVector::ZeroVector;
	if (!Monster->IsDead()) Monster->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	if (Monster->HasAuthority() && !Monster->IsDead())
	{
		if (bPausedByUs && PausedBrain.IsValid()) PausedBrain->ResumeLogic(TEXT("Monster spawn exit reached"));
		if (auto* AI=Cast<AAIController>(Monster->GetController())) if (auto* BB=AI->GetBlackboardComponent())
		{
			BB->SetValueAsVector(TEXT("HomeLocation"),Monster->GetActorLocation());
			const APawn* Nearest=nullptr; float Best=MAX_flt;
			for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
			{
				const APawn* P=It->Get()?It->Get()->GetPawn():nullptr;
				const auto* Character=Cast<AWHCharacter>(P);
				if (!P || (Character && Character->IsDead())) continue;
				const auto* Room=Monster->GetOwner()?Monster->GetOwner()->FindComponentByClass<UWHRoomComponent>():nullptr;
				if (Room && !Room->GetPlayersInRoom().Contains(P->GetPlayerState())) continue;
				const float D=FVector::DistSquared(P->GetActorLocation(),Monster->GetActorLocation());
				if (D<Best) { Best=D; Nearest=P; }
			}
			if (Nearest) { BB->SetValueAsVector(TEXT("InvestigateLocation"),Nearest->GetActorLocation()); BB->SetValueAsBool(TEXT("HasInvestigateLocation"),true); BB->SetValueAsBool(TEXT("ShouldReturnHome"),false); }
		}
	}
}
void UWHMonsterSpawnEmergenceComponent::OnRep_Motion()
{
	if (!Motion.bStarted) return;
	if (!Motion.bFinished) StartLocal();
	else if (bLocalEmerging) { GetOwner()->SetActorLocation(Motion.End,false); FinishLocal(); }
	// A late joiner receiving an already finished snapshot must not move a fighting monster back to the doorway.
}
bool UWHMonsterSpawnEmergenceComponent::TryFinish()
{
	auto* Monster=Cast<AWHMonsterCharacterBase>(GetOwner()); if (!Monster) return false;
	const auto* Capsule=Monster->GetCapsuleComponent();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(SpawnExitRelease),false,Monster);
	const auto Shape=FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(),Capsule->GetScaledCapsuleHalfHeight());
	if (!Monster->IsDead() && GetWorld()->OverlapBlockingTestByChannel(Motion.End,FQuat::Identity,ECC_Pawn,Shape,Q))
	{
		// A player may step onto a reserved point during the animation. Find a nearby clear floor
		// rather than enabling collision inside the player or leaving the monster stuck in the doorway.
		bool bFound=false;
		for (int32 Ring=1;Ring<=5 && !bFound;++Ring) for (int32 I=0;I<8;++I)
		{
			const float Angle=I*PI/4.f;
			const FVector Candidate=Motion.End+FVector(FMath::Cos(Angle),FMath::Sin(Angle),0)*Ring*100.f;
			FHitResult Hit;
			if (!GetWorld()->LineTraceSingleByChannel(Hit,Candidate+FVector(0,0,150),Candidate-FVector(0,0,250),ECC_Visibility,Q) || Hit.bStartPenetrating || Hit.ImpactNormal.Z<.6f) continue;
			if (Hit.GetComponent() && Hit.GetComponent()->ComponentHasTag(TEXT("SpawnExitIgnoredGeometry"))) continue;
			const FVector Position=Hit.ImpactPoint+FVector(0,0,Capsule->GetScaledCapsuleHalfHeight()+2.f);
			if (FMath::Abs(Position.Z-Motion.End.Z)>100.f) continue;
			if (!GetWorld()->OverlapBlockingTestByChannel(Position,FQuat::Identity,ECC_Pawn,Shape,Q)) { Motion.End=Position; bFound=true; break; }
		}
		if (!bFound) return false;
	}
	Motion.bFinished=true; Monster->SetActorLocation(Motion.End,false); FinishLocal(); Monster->ForceNetUpdate(); return true;
}
void UWHMonsterSpawnEmergenceComponent::TickComponent(float Delta,ELevelTick Type,FActorComponentTickFunction* Fn)
{
	Super::TickComponent(Delta,Type,Fn);
	auto* Monster=Cast<AWHMonsterCharacterBase>(GetOwner()); if (!Monster || !bLocalEmerging) return;
	const float Alpha=FMath::Clamp((SpawnExitServerTime(this)-Motion.ServerStart)/Motion.Duration,0.f,1.f);
	const float Split=.45f;
	const FVector Next=Alpha<Split?FMath::Lerp(Motion.Start,Motion.Mouth,Alpha/Split):FMath::Lerp(Motion.Mouth,Motion.End,(Alpha-Split)/(1.f-Split));
	Monster->GetCharacterMovement()->Velocity=Delta>0?(Next-Monster->GetActorLocation())/Delta:FVector::ZeroVector;
	Monster->SetActorLocation(Next,false);
	if (Monster->HasAuthority() && (Alpha>=1.f || Monster->IsDead())) TryFinish();
}

UWHMonsterSpawnExitComponent::UWHMonsterSpawnExitComponent()
{
	PrimaryComponentTick.bCanEverTick=false;
	ComponentTags.Add(TEXT("MonsterSpawnExit"));
}
bool UWHMonsterSpawnExitComponent::FindReleasePoint(const AWHMonsterCharacterBase* Defaults,FVector& Out) const
{
	if (!Defaults) return false;
	const auto* Capsule=Defaults->GetCapsuleComponent();
	const float R=Capsule->GetScaledCapsuleRadius(),H=Capsule->GetScaledCapsuleHalfHeight();
	if (!ReleaseZoneComponentName.IsNone())
	{
		TInlineComponentArray<UDungeonContentZoneComponent*> Zones(GetOwner());
		UDungeonContentZoneComponent* Zone = nullptr;
		for (auto* Candidate : Zones) if (Candidate->GetFName() == ReleaseZoneComponentName) { Zone = Candidate; break; }
		if (!Zone) return false;
		FRandomStream PlacementRandom(FMath::Rand());
		FCollisionQueryParams Clearance(SCENE_QUERY_STAT(SpawnEntranceRelease), false);
		const float Spacing = FMath::Max(90.f, 2.f * R + 20.f);
		for (int32 Attempt = 0; Attempt < 8; ++Attempt)
		{
			FVector Point;
			if (!Zone->FindSpawnPoint(PlacementRandom, R, 8, 350.f, Point)) continue;
			Point.Z += H + 2.f;
			if (GetWorld()->OverlapBlockingTestByChannel(Point, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(R,H), Clearance)) continue;
			bool bReserved = false;
			for (const auto& Weak : Reservations)
				if (Weak.IsValid() && Weak->IsEmerging() && FVector::DistSquared2D(Point,Weak->GetDestination()) < FMath::Square(Spacing) && FMath::Abs(Point.Z-Weak->GetDestination().Z) < 2.f*H) { bReserved = true; break; }
			if (!bReserved) { Out = Point; return true; }
		}
		return false;
	}
	FCollisionQueryParams FloorQ(SCENE_QUERY_STAT(SpawnExitFloor),false);
	TInlineComponentArray<UStaticMeshComponent*> Meshes(GetOwner());
	for (const auto* M:Meshes) if (M->ComponentHasTag(TEXT("SpawnExitIgnoredGeometry"))) FloorQ.AddIgnoredComponent(M);
	FCollisionQueryParams ClearanceQ(SCENE_QUERY_STAT(SpawnExitClearance),false);
	const float Spacing=FMath::Max(90.f,2.f*R+20.f);
	const TArray<float> Lanes={0.f,-1.f,1.f,-2.f,2.f,-3.f,3.f};
	for (int32 Row=0;Row<4;++Row) for (int32 I=0;I<Lanes.Num();++I)
	{
		const float Lane=Lanes[(I+SpawnSerial)%Lanes.Num()];
		FVector Point=GetComponentLocation()+GetForwardVector()*(ReleaseDistance+Row*Spacing)+GetRightVector()*Lane*Spacing;
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByChannel(Hit,Point+FVector(0,0,350),Point-FVector(0,0,700),ECC_Visibility,FloorQ) || Hit.bStartPenetrating || Hit.ImpactNormal.Z<.6f) continue;
		Point=Hit.ImpactPoint;
		if (auto* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld())) if (Nav->GetDefaultNavDataInstance(FNavigationSystem::DontCreate))
		{
			FNavLocation Projected;
			if (!Nav->ProjectPointToNavigation(Point,Projected,FVector(80,80,120))) continue;
			Point=Projected.Location;
		}
		Point.Z+=H+2.f;
		if (GetWorld()->OverlapBlockingTestByChannel(Point,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(R,H),ClearanceQ)) continue;
		bool bReserved=false;
		for (const auto& Weak:Reservations) if (Weak.IsValid() && Weak->IsEmerging() && FVector::DistSquared2D(Point,Weak->GetDestination())<FMath::Square(Spacing) && FMath::Abs(Point.Z-Weak->GetDestination().Z)<2.f*H) { bReserved=true; break; }
		if (!bReserved) { Out=Point; return true; }
	}
	return false;
}
AWHMonsterCharacterBase* UWHMonsterSpawnExitComponent::SpawnMonster(TSubclassOf<AWHMonsterCharacterBase> MonsterClass)
{
	if (!GetOwner()->HasAuthority() || !MonsterClass) return nullptr;
	const auto* Defaults=MonsterClass->GetDefaultObject<AWHMonsterCharacterBase>();
	FVector End; if (!FindReleasePoint(Defaults,End)) return nullptr;
	const float H=Defaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FVector Start=GetComponentLocation()+FVector(0,0,H+2.f);
	FVector Mouth=Start+GetForwardVector()*MouthDistance; Mouth.Z=FMath::Lerp(Start.Z,End.Z,.4f);
	const FTransform SpawnTransform(GetComponentRotation(),Start);
	auto* Monster=GetWorld()->SpawnActorDeferred<AWHMonsterCharacterBase>(MonsterClass,SpawnTransform,GetOwner(),nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Monster) return nullptr;
	Monster->SetActorEnableCollision(false);
	Monster->FinishSpawning(SpawnTransform);
	if (!Monster->GetController()) Monster->SpawnDefaultController();
	auto* Motion=NewObject<UWHMonsterSpawnEmergenceComponent>(Monster);
	Monster->AddInstanceComponent(Motion); Motion->RegisterComponent(); Motion->Initialize(Start,Mouth,End,EmergenceDuration);
	Reservations.RemoveAll([](const auto& W){return !W.IsValid() || !W->IsEmerging();}); Reservations.Add(Motion);
	++SpawnSerial;
	return Monster;
}
