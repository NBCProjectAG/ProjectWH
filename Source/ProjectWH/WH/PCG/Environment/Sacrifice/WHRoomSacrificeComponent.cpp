#include "WHRoomSacrificeComponent.h"
#include "WHSacrificeChest.h"
#include "WHSacrificeChestInteractionComponent.h"
#include "WHSacrificeParticipantComponent.h"
#include "WHRitualDebugWidget.h"
#include "WH/PCG/WHRoomComponent.h"
#include "WH/PCG/WHRoomMonsterSpawnerComponent.h"
#include "Components/DungeonContentZoneComponent.h"
#include "Generation/DungeonContentSet.h"
#include "WH/Interaction/WHLootComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DecalComponent.h"
#include "GameFramework/PlayerController.h"
#include "AIController.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISense_Sight.h"
#include "WH/Characters/WHCharacter.h"
#include "Rooms/DungeonRoomBase.h"
#include "NiagaraSystem.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"

UWHRoomSacrificeComponent::UWHRoomSacrificeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = .03f;
	SetIsReplicatedByDefault(true);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetHiddenInGame(true);
	ShapeColor = FColor(220,200,170);
	InitSphereRadius(InitialRadius);
	ChestClass = AWHSacrificeChest::StaticClass();
}

void UWHRoomSacrificeComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UWHRoomSacrificeComponent,State);
	DOREPLIFETIME(UWHRoomSacrificeComponent,SacrificeCount);
	DOREPLIFETIME(UWHRoomSacrificeComponent,StartServerTime);
	DOREPLIFETIME(UWHRoomSacrificeComponent,CompletionServerTime);
	DOREPLIFETIME(UWHRoomSacrificeComponent,CompletionElapsed);
	DOREPLIFETIME(UWHRoomSacrificeComponent,SelectedRewardGrade);
	DOREPLIFETIME(UWHRoomSacrificeComponent,LastDeathResult);
	DOREPLIFETIME(UWHRoomSacrificeComponent,Chest);
}

void UWHRoomSacrificeComponent::OnRegister()
{
	Super::OnRegister();
	SetSphereRadius(GetCurrentRadius(),false);
	if (GetWorld() && !GetWorld()->IsGameWorld()) UpdateVisuals();
}

#if WITH_EDITOR
void UWHRoomSacrificeComponent::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	SetSphereRadius(FMath::Max(1.f,InitialRadius),false);
	UpdateVisuals();
}
#endif

float UWHRoomSacrificeComponent::ServerTime() const
{
	if (!GetWorld()) return 0.f;
	if (const AGameStateBase* GS = GetWorld()->GetGameState()) return GS->GetServerWorldTimeSeconds();
	return GetWorld()->GetTimeSeconds();
}

float UWHRoomSacrificeComponent::GetElapsedSeconds() const
{
	if (State == EWHSacrificeState::Waiting) return 0.f;
	// Completing also needs an advancing clock for the returning visual.
	if (State == EWHSacrificeState::RewardReady) return CompletionElapsed;
	return FMath::Max(0.f,ServerTime()-StartServerTime);
}

float UWHRoomSacrificeComponent::GetCurrentRadius() const
{
	const float Progress = FMath::Clamp(float(SacrificeCount)/FMath::Max(1,RequiredSacrifices),0.f,1.f);
	return FMath::Lerp(FMath::Max(1.f,InitialRadius),FMath::Clamp(FinalRadius,1.f,FMath::Max(1.f,InitialRadius)),Progress);
}

bool UWHRoomSacrificeComponent::IsInsideCircle(FVector Position) const
{
	return FMath::Abs(Position.Z-GetComponentLocation().Z)<=DeathHeightTolerance
		&& FVector::DistSquared2D(Position,GetComponentLocation())<=FMath::Square(GetCurrentRadius());
}

bool UWHRoomSacrificeComponent::IsEligibleActor(const AActor* Actor) const
{
	if (!Actor || (EligibleActorClasses.IsEmpty() && RequiredActorTags.IsEmpty())) return false;
	if (!EligibleActorClasses.IsEmpty())
	{
		bool Match = false;
		for (const TSubclassOf<AActor>& Type : EligibleActorClasses)
		{
			if (Type && (bIncludeChildClasses ? Actor->IsA(Type) : Actor->GetClass()==Type.Get())) { Match=true; break; }
		}
		if (!Match) return false;
	}
	for (FName Tag : RequiredActorTags) if (!Actor->ActorHasTag(Tag)) return false;
	return true;
}

bool UWHRoomSacrificeComponent::SelectReward(float Seconds,FDataTableRowHandle& Profile,FName& Grade) const
{
	if (!FMath::IsFinite(Seconds) || Seconds<0.f) return false;
	const FWHRitualRewardRule* Best = nullptr;
	for (const FWHRitualRewardRule& Rule : RewardRules)
	{
		if (FMath::IsFinite(Rule.WithinSeconds) && Rule.WithinSeconds>=0.f
			&& Seconds<=Rule.WithinSeconds && (!Best || Rule.WithinSeconds<Best->WithinSeconds)) Best=&Rule;
	}
	Profile = Best ? Best->LootProfile : FallbackLootProfile;
	Grade = Best ? Best->Grade : FallbackGrade;
	return Profile.DataTable && !Profile.RowName.IsNone()
		&& Profile.DataTable->GetRowStruct() && Profile.DataTable->GetRowStruct()->IsChildOf(FWHLootTableRowStruct::StaticStruct())
		&& Profile.DataTable->FindRow<FWHLootTableRowStruct>(Profile.RowName,TEXT("RitualReward"),false);
}

bool UWHRoomSacrificeComponent::ValidateSettings(FString& Reason) const
{
	if (RequiredSacrifices<1 || !FMath::IsFinite(InitialRadius) || !FMath::IsFinite(FinalRadius)
		|| FinalRadius<=0.f || InitialRadius<FinalRadius || DeathHeightTolerance<=0.f)
	{ Reason=TEXT("Invalid sacrifice target or circle radii"); return false; }
	if (EligibleActorClasses.IsEmpty() && RequiredActorTags.IsEmpty())
	{ Reason=TEXT("Specify sacrifice classes or actor tags"); return false; }
	FDataTableRowHandle Profile;FName Grade;
	// Always validate the fallback as well as every configured time tier.
	const UDataTable* Table = FallbackLootProfile.DataTable;
	if (!Table || !Table->GetRowStruct() || !Table->GetRowStruct()->IsChildOf(FWHLootTableRowStruct::StaticStruct())
		|| !Table->FindRow<FWHLootTableRowStruct>(FallbackLootProfile.RowName,TEXT("RitualFallback"),false))
	{ Reason=TEXT("Choose an existing fallback loot-profile row"); return false; }
	TSet<float> Limits;
	for (const FWHRitualRewardRule& Rule : RewardRules)
	{
		if (!FMath::IsFinite(Rule.WithinSeconds) || Rule.WithinSeconds<0.f || Limits.Contains(Rule.WithinSeconds)
			|| !SelectReward(Rule.WithinSeconds,Profile,Grade))
		{ Reason=TEXT("Invalid or duplicate time reward threshold/profile"); return false; }
		Limits.Add(Rule.WithinSeconds);
	}
	if (!ChestClass || ChestTransitionDuration<=0.f) { Reason=TEXT("Chest class/transition is invalid"); return false; }
	return ValidateSpawnerSettings(Reason);
}

bool UWHRoomSacrificeComponent::ValidateSpawnerSettings(FString& Reason) const
{
	// Other rooms may report offerings from their own actors instead of using scheduled monsters.
	if (SpawnerSchedule.IsEmpty()) { Reason.Reset(); return true; }
	if (!GetOwner()) { Reason=TEXT("Scheduled spawners require a room owner"); return false; }
	TInlineComponentArray<UWHRoomMonsterSpawnerComponent*> Spawners(GetOwner());
	TInlineComponentArray<UDungeonContentZoneComponent*> Zones(GetOwner());
	TSet<FName> Names;
	int64 Capacity=0;
	bool bUnlimitedEligibleSpawns=false;
	for (const FWHRitualSpawnerStart& Entry : SpawnerSchedule)
	{
		const auto Fail=[&](const TCHAR* Detail)
		{
			Reason=FString::Printf(TEXT("Spawner '%s': %s"),*Entry.SpawnerComponentName.ToString(),Detail);
			return false;
		};
		if (Entry.SpawnerComponentName.IsNone() || Names.Contains(Entry.SpawnerComponentName))
			return Fail(TEXT("choose a unique, non-empty component name"));
		Names.Add(Entry.SpawnerComponentName);
		if (!FMath::IsFinite(Entry.StartDelay) || Entry.StartDelay<0.f)
			return Fail(TEXT("start delay must be finite and non-negative"));
		const UWHRoomMonsterSpawnerComponent* Spawner=nullptr;
		for (const UWHRoomMonsterSpawnerComponent* Candidate : Spawners)
			if (Candidate->GetFName()==Entry.SpawnerComponentName) { Spawner=Candidate;break; }
		if (!Spawner) return Fail(TEXT("component does not exist on this room"));
		if (Spawner->bSpawnOnRoomStart || Spawner->bStartByTimedCombatRule || Spawner->SpawnerNumber!=0)
			return Fail(TEXT("scheduled ritual spawners must be started only by the ritual"));
		if (Spawner->MinSpawnCount<0 || Spawner->MaxSpawnCount<Spawner->MinSpawnCount
			|| !FMath::IsFinite(Spawner->RepeatInterval) || Spawner->RepeatInterval<0.f
			|| Spawner->MaxWaveCount<0 || Spawner->MaxLivingMonsters<0)
			return Fail(TEXT("invalid spawn count, repeat interval, wave limit, or living limit"));
		if (!Spawner->MonsterSet || Spawner->MonsterSet->Entries.IsEmpty())
			return Fail(TEXT("choose a non-empty monster set"));
		bool bHasEligibleClass=false;
		for (const FDungeonContentPoolEntryStruct& PoolEntry : Spawner->MonsterSet->Entries)
		{
			const UClass* MonsterClass=PoolEntry.ContentClass.Get();
			if (!MonsterClass || !MonsterClass->IsChildOf(AWHMonsterCharacterBase::StaticClass())
				|| MonsterClass->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
				return Fail(TEXT("monster set contains an invalid or unspawnable monster class"));
			bool bClassMatches=EligibleActorClasses.IsEmpty();
			for (const TSubclassOf<AActor>& Type : EligibleActorClasses)
				if (Type && (bIncludeChildClasses ? MonsterClass->IsChildOf(Type.Get()) : MonsterClass==Type.Get())) bClassMatches=true;
			// Actor tags may be added after spawning: this is an upper bound, not a completion guarantee.
			bHasEligibleClass|=bClassMatches;
		}
		bool bHasZone=false;
		for (const UDungeonContentZoneComponent* Zone : Zones)
			if (IsValid(Zone) && Zone->Category==EDungeonContentCategoryType::Monster
				&& (Spawner->ZoneTag.IsNone() || Zone->ComponentHasTag(Spawner->ZoneTag))
				&& (Spawner->ZoneComponentName.IsNone() || Zone->GetFName()==Spawner->ZoneComponentName)) bHasZone=true;
		if (!bHasZone) return Fail(TEXT("no matching Monster spawn zone (check zone name/tag/category)"));
		if (!bHasEligibleClass || Spawner->MaxSpawnCount==0) continue; // Optional/distraction spawners need not supply offerings.
		if (Spawner->RepeatInterval>0.f && Spawner->MaxWaveCount==0) bUnlimitedEligibleSpawns=true;
		else
		{
			const int64 Waves=Spawner->RepeatInterval>0.f ? Spawner->MaxWaveCount : 1;
			const int64 PerWave=Spawner->MaxLivingMonsters>0 ? FMath::Min(Spawner->MaxSpawnCount,Spawner->MaxLivingMonsters) : Spawner->MaxSpawnCount;
			Capacity=FMath::Min<int64>(RequiredSacrifices,Capacity+PerWave*Waves);
		}
	}
	if (!bUnlimitedEligibleSpawns && Capacity<RequiredSacrifices)
	{
		Reason=FString::Printf(TEXT("Scheduled spawners can supply at most %lld eligible monsters, but the sacrifice goal is %d; increase waves/counts or use unlimited repetition"),Capacity,RequiredSacrifices);
		return false;
	}
	Reason.Reset();return true;
}

void UWHRoomSacrificeComponent::BeginPlay()
{
	Super::BeginPlay();
	Room = GetOwner()->FindComponentByClass<UWHRoomComponent>();
	UpdateVisuals();
	if (!GetOwner()->HasAuthority()) return;
	if (!Room.IsValid()) { UE_LOG(LogTemp,Error,TEXT("[Ritual] Missing WHRoom component")); return; }
	// Own the rule per runtime room instead of referencing a Blueprint template's private inline object.
	Room->ConfigureManualClearRule();
	Room->OnRoomMonsterRegistered.AddUObject(this,&ThisClass::RegisterParticipant);
	Room->OnRoomInitialized.AddUObject(this,&ThisClass::SpawnChestAfterRoomPlacement);
	for (AActor* Actor : Room->GetRoomMonsters()) RegisterParticipant(Actor);
	if (bInitializeStandalonePreview && GetNetMode()==NM_Standalone)
	{
		Room->InitRoom(true,{});Room->StartRoom();
	}
	GetOwner()->ForceNetUpdate();
}

void UWHRoomSacrificeComponent::SpawnChestAfterRoomPlacement(UWHRoomComponent* InitializedRoom)
{
	if (InitializedRoom != Room.Get() || !GetOwner()->HasAuthority() || IsValid(Chest)) return;
	if (ChestClass)
	{
		const FTransform Pose(GetComponentQuat(),GetComponentLocation());
		Chest=GetWorld()->SpawnActorDeferred<AWHSacrificeChest>(ChestClass,Pose,GetOwner(),nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Chest)
		{
			Chest->SetRitual(this);
			Chest->FinishSpawning(Pose);
			if (!ChestPreviewComponentName.IsNone() && Chest->Mesh)
			{
				TInlineComponentArray<USceneComponent*> Components(GetOwner());
				for (const USceneComponent* Component : Components)
				{
					if (Component && Component->GetFName()==ChestPreviewComponentName)
					{
						// The chest mesh can have its own relative transform; match the preview mesh in world space.
						const FQuat RotationDelta=Component->GetComponentQuat()*Chest->Mesh->GetComponentQuat().Inverse();
						Chest->SetActorRotation(RotationDelta*Chest->GetActorQuat());
						Chest->SetActorLocation(Chest->GetActorLocation()+Component->GetComponentLocation()-Chest->Mesh->GetComponentLocation());
						break;
					}
				}
			}
			Room->AddRoomActor(Chest);
		}
	}
	GetOwner()->ForceNetUpdate();
}

bool UWHRoomSacrificeComponent::CanStart(const APawn* Instigator) const
{
	if (!Instigator || !Chest || State!=EWHSacrificeState::Waiting) return false;
	const UAbilitySystemComponent* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Instigator);
	const FGameplayTag Dead=FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"),false);
	if (ASC && Dead.IsValid() && ASC->HasMatchingGameplayTag(Dead)) return false;
	if (FVector::DistSquared(Instigator->GetActorLocation(),Chest->GetActorLocation())>FMath::Square(450.f)) return false;
	return !GetOwner()->HasAuthority() || (Room.IsValid() && Room->GetRoomState()==EWHRoomStateType::Active);
}

bool UWHRoomSacrificeComponent::TryStart(APawn* Instigator)
{
	if (!GetOwner()->HasAuthority() || !CanStart(Instigator)) return false;
	FString Reason;
	if (!ValidateSettings(Reason)) { UE_LOG(LogTemp,Error,TEXT("[Ritual] %s"),*Reason);return false; }
	TInlineComponentArray<UWHRoomMonsterSpawnerComponent*> Spawners(GetOwner());
	for (const FWHRitualSpawnerStart& Entry : SpawnerSchedule)
		for (const UWHRoomMonsterSpawnerComponent* Spawner : Spawners)
			if (Spawner->GetFName()==Entry.SpawnerComponentName && !Spawner->CanStartSpawning())
			{ UE_LOG(LogTemp,Error,TEXT("[Ritual] Spawner '%s' is not ready or has already started"),*Entry.SpawnerComponentName.ToString());return false; }
	State=EWHSacrificeState::Running;SacrificeCount=0;CountedActors.Reset();StartServerTime=ServerTime();
	for (const FWHRitualSpawnerStart& Entry : SpawnerSchedule)
	{
		if (Entry.StartDelay<=0.f) StartScheduledSpawner(Entry.SpawnerComponentName);
		else
		{
			FTimerHandle Handle;
			GetWorld()->GetTimerManager().SetTimer(Handle,FTimerDelegate::CreateUObject(this,&ThisClass::StartScheduledSpawner,Entry.SpawnerComponentName),Entry.StartDelay,false);
			SpawnerTimers.Add(Handle);
		}
	}
	OnRep_Ritual();GetOwner()->ForceNetUpdate();return true;
}

void UWHRoomSacrificeComponent::StartScheduledSpawner(FName ComponentName)
{
	if (State!=EWHSacrificeState::Running || !GetOwner()->HasAuthority()) return;
	TInlineComponentArray<UWHRoomMonsterSpawnerComponent*> Spawners(GetOwner());
	for (UWHRoomMonsterSpawnerComponent* Spawner : Spawners)
		if (Spawner->GetFName()==ComponentName) { Spawner->StartSpawning();return; }
	UE_LOG(LogTemp,Warning,TEXT("[Ritual] Unknown spawner %s"),*ComponentName.ToString());
}

void UWHRoomSacrificeComponent::RegisterParticipant(AActor* Actor)
{
	if (!GetOwner()->HasAuthority() || !IsValid(Actor) || Actor==GetOwner() || Actor==Chest) return;
	UWHSacrificeParticipantComponent* Adapter=Actor->FindComponentByClass<UWHSacrificeParticipantComponent>();
	if (!Adapter)
	{
		Adapter=NewObject<UWHSacrificeParticipantComponent>(Actor);
		Actor->AddInstanceComponent(Adapter);Adapter->RegisterComponent();
	}
	Adapter->Initialize(this);
	TWeakObjectPtr<AActor> WeakActor=Actor;
	GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this,[this,WeakActor]()
	{
		if (WeakActor.IsValid()) ConfigureSpawnAwareness(WeakActor.Get());
	}));
}

void UWHRoomSacrificeComponent::ConfigureSpawnAwareness(AActor* Actor)
{
	AWHMonsterCharacterBase* Monster=Cast<AWHMonsterCharacterBase>(Actor);
	if (!Monster || Monster->IsDead()) return;
	AAIController* AI=Cast<AAIController>(Monster->GetController());
	if (!AI) return;
	if (UAIPerceptionComponent* Perception=AI->GetPerceptionComponent())
	{
		if (UAISenseConfig_Sight* Sight=Cast<UAISenseConfig_Sight>(Perception->GetSenseConfig(UAISense::GetSenseID<UAISense_Sight>())))
		{
			Sight->SightRadius=FMath::Max(Sight->SightRadius,SpawnSightRadius);
			Sight->LoseSightRadius=FMath::Max(Sight->LoseSightRadius,Sight->SightRadius+300.f);
			Perception->ConfigureSense(*Sight);
		}
		Perception->RequestStimuliListenerUpdate();
	}
	if (!bFacePlayersOnSpawn) return;
	APawn* Nearest=nullptr;double Distance=TNumericLimits<double>::Max();
	for (FConstPlayerControllerIterator It=GetWorld()->GetPlayerControllerIterator();It;++It)
	{
		APlayerController* PC=It->Get();
		AWHCharacter* Player=PC ? Cast<AWHCharacter>(PC->GetPawn()) : nullptr;
		if (!Player || Player->IsDead() || !IsLocalViewerInRoom(Player)) continue;
		const double D=FVector::DistSquared2D(Actor->GetActorLocation(),Player->GetActorLocation());
		if (D<Distance) { Distance=D;Nearest=Player; }
	}
	if (Nearest)
	{
		FRotator Facing=(Nearest->GetActorLocation()-Actor->GetActorLocation()).Rotation();Facing.Pitch=0;Facing.Roll=0;
		Actor->SetActorRotation(Facing);AI->SetControlRotation(Facing);
	}
	// Perception still performs the normal distance/visibility checks; walls are not bypassed.
}

void UWHRoomSacrificeComponent::HandleParticipantDeath(UWHSacrificeParticipantComponent* Participant,const FVector& Position)
{
	if (!GetOwner()->HasAuthority() || !Participant || Participant->GetRitual()!=this) return;
	const EWHSacrificeState Before=State;
	EWHSacrificeDeathResult Result=EWHSacrificeDeathResult::Completion;
	if (Before==EWHSacrificeState::Running)
	{
		Result=!IsEligibleActor(Participant->GetOwner()) ? EWHSacrificeDeathResult::WrongType
			: !IsInsideCircle(Position) ? EWHSacrificeDeathResult::Outside : EWHSacrificeDeathResult::Offering;
	}
	const bool Accepted=AcceptDeath(Participant,Position);
	if (Before!=EWHSacrificeState::Running && Before!=EWHSacrificeState::Completing) return;
	if (!Accepted && Result==EWHSacrificeDeathResult::Offering) return; // No cue for duplicate reports.
	LastDeathResult=Result;
	MulticastDeathVisual(Position,Result);
	GetOwner()->ForceNetUpdate();
}

bool UWHRoomSacrificeComponent::AcceptDeath(UWHSacrificeParticipantComponent* Participant,const FVector& Position)
{
	if (!GetOwner()->HasAuthority() || State!=EWHSacrificeState::Running || !Participant
		|| Participant->GetRitual()!=this || !Participant->HasReportedDeath()) return false;
	AActor* Actor=Participant->GetOwner();
	if (!Actor || CountedActors.Contains(Actor) || !IsEligibleActor(Actor) || !IsInsideCircle(Position)) return false;
	CountedActors.Add(Actor);SacrificeCount=FMath::Min(SacrificeCount+1,RequiredSacrifices);
	MulticastAbsorb(Position);OnRep_Ritual();GetOwner()->ForceNetUpdate();
	if (SacrificeCount>=RequiredSacrifices) CompleteRitual();
	return true;
}

void UWHRoomSacrificeComponent::StopSpawners()
{
	if (!GetWorld()) return;
	for (FTimerHandle& Handle : SpawnerTimers) GetWorld()->GetTimerManager().ClearTimer(Handle);
	SpawnerTimers.Reset();
	TInlineComponentArray<UWHRoomMonsterSpawnerComponent*> Spawners(GetOwner());
	for (UWHRoomMonsterSpawnerComponent* Spawner : Spawners) Spawner->StopSpawning();
}

void UWHRoomSacrificeComponent::CompleteRitual()
{
	if (State!=EWHSacrificeState::Running || !GetOwner()->HasAuthority()) return;
	// Close the count gate BEFORE the finishing deaths fire their delegates.
	State=EWHSacrificeState::Completing;CompletionServerTime=ServerTime();CompletionElapsed=CompletionServerTime-StartServerTime;
	StopSpawners();
	if (!SelectReward(CompletionElapsed,ChosenProfile,SelectedRewardGrade))
	{ UE_LOG(LogTemp,Error,TEXT("[Ritual] Reward profile became invalid"));return; }
	if (Room.IsValid())
	{
		for (AActor* Monster : Room->GetLivingRoomMonsters())
		{
			RegisterParticipant(Monster);
			if (UAbilitySystemComponent* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Monster))
				ASC->SetNumericAttributeBase(UWHCharacterAttributeSet::GetHealthAttribute(),0.f);
		}
	}
	OnRep_Ritual();GetOwner()->ForceNetUpdate();
	GetWorld()->GetTimerManager().SetTimer(RewardTimer,FTimerDelegate::CreateWeakLambda(this,[this]()
	{
		if (!Chest || State!=EWHSacrificeState::Completing) return;
		if (!Chest->Interaction->ActivateLootFromProfile(ChosenProfile))
		{ UE_LOG(LogTemp,Error,TEXT("[Ritual] Could not unlock chest"));return; }
		State=EWHSacrificeState::RewardReady;OnRep_Ritual();GetOwner()->ForceNetUpdate();
		if (Room.IsValid()) Room->ClearRoom();
	}),FMath::Max(.1f,ChestTransitionDuration),false);
}

void UWHRoomSacrificeComponent::MulticastAbsorb_Implementation(FVector_NetQuantize Position)
{
	if (GetNetMode()==NM_DedicatedServer || !GetWorld()) return;
	PulseUntil=GetWorld()->GetTimeSeconds()+.32f;
	if (!AbsorbMaterial) return;
	UStaticMeshComponent* Wisp=NewObject<UStaticMeshComponent>(GetOwner());
	Wisp->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	Wisp->SetCollisionEnabled(ECollisionEnabled::NoCollision);Wisp->SetCastShadow(false);Wisp->RegisterComponent();
	Wisp->SetWorldLocation(Position);Wisp->SetWorldScale3D(FVector(.22f));
	Wisp->SetMaterial(0,AbsorbMaterial);
	Wisps.Add(Wisp);WispStarts.Add(Position);WispStartTimes.Add(GetWorld()->GetTimeSeconds());
}

void UWHRoomSacrificeComponent::UpdateVisuals()
{
	if (!GetOwner()) return;
	if (!Circle)
	{
		TInlineComponentArray<UDecalComponent*> Decals(GetOwner());
		for (UDecalComponent* Decal : Decals) if (Decal->ComponentHasTag(TEXT("SacrificeCircle"))) { Circle=Decal;break; }
	}
	if (!Circle) return;
	const bool Game=GetWorld() && GetWorld()->IsGameWorld();
	const float Radius=Game ? GetCurrentRadius() : InitialRadius;
	const float ArtworkRadius=Radius/FMath::Max(.1f,TextureRadiusFraction);
	const FVector DesiredSize(FMath::Max(1.f,CircleProjectionDepth),ArtworkRadius,ArtworkRadius);
	if (!Circle->DecalSize.Equals(DesiredSize,.1f)) { Circle->DecalSize=DesiredSize;Circle->MarkRenderStateDirty(); }
	Circle->SetVisibility(!Game || State!=EWHSacrificeState::Waiting);
	if (!CircleMID && CircleMaterial)
	{
		Circle->SetDecalMaterial(CircleMaterial);
		CircleMID=Circle->CreateDynamicMaterialInstance();
	}
	if (CircleMID)
	{
		const float P=FMath::Clamp(float(SacrificeCount)/FMath::Max(1,RequiredSacrifices),0.f,1.f);
		CircleMID->SetVectorParameterValue(TEXT("Tint"),FMath::Lerp(StartColor,EndColor,P));
		float Pulse=GetWorld() && GetWorld()->GetTimeSeconds()<PulseUntil ? .65f : 0.f;
		if (Game && State==EWHSacrificeState::Completing)
		{
			Pulse=FMath::Max(Pulse,FMath::Clamp(1.f-(ServerTime()-CompletionServerTime)/.4f,0.f,1.f));
		}
		CircleMID->SetScalarParameterValue(TEXT("Pulse"),Pulse);
		CircleMID->SetScalarParameterValue(TEXT("Opacity"),Game && State==EWHSacrificeState::RewardReady ? .20f : .72f);
	}
}

void UWHRoomSacrificeComponent::OnRep_Ritual()
{
	SetSphereRadius(GetCurrentRadius(),false);UpdateVisuals();OnRitualChanged.Broadcast();
}

void UWHRoomSacrificeComponent::TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* Function)
{
	Super::TickComponent(DeltaTime,TickType,Function);UpdateVisuals();UpdateDebugWidgets();
	if (!GetWorld()) return;
	for (int32 I=Wisps.Num()-1;I>=0;--I)
	{
		const float P=FMath::Clamp((GetWorld()->GetTimeSeconds()-WispStartTimes[I])/1.2f,0.f,1.f);
		if (!Wisps[I] || P>=1.f)
		{
			if (Wisps[I]) Wisps[I]->DestroyComponent();Wisps.RemoveAt(I);WispStarts.RemoveAt(I);WispStartTimes.RemoveAt(I);continue;
		}
		FVector Pos=FMath::Lerp(WispStarts[I],GetComponentLocation()+FVector(0,0,25),P);
		Pos.Z+=FMath::Sin(P*PI)*120.f;Wisps[I]->SetWorldLocation(Pos);Wisps[I]->SetWorldScale3D(FVector(.22f*(1.f-P)));
	}
	for (int32 I=DeathCues.Num()-1;I>=0;--I)
	{
		FWHRitualDeathCue& Cue=DeathCues[I];
		const float P=FMath::Clamp((GetWorld()->GetTimeSeconds()-Cue.Started)/FMath::Max(.2f,DeathVFXDuration),0.f,1.f);
		if (P>=1.f)
		{
			if (IsValid(Cue.Niagara)) Cue.Niagara->DestroyComponent();
			if (IsValid(Cue.Glow)) Cue.Glow->DestroyComponent();
			DeathCues.RemoveAt(I);continue;
		}
		if (Cue.Material) Cue.Material->SetScalarParameterValue(TEXT("Opacity"),FMath::Square(1.f-P));
		if (Cue.Glow)
		{
			const float S=Cue.bAccepted ? FMath::Lerp(.8f,.25f,P) : FMath::Lerp(.6f,1.2f,P);
			Cue.Glow->SetWorldScale3D(FVector(S,S,S*1.4f));
		}
	}
}

void UWHRoomSacrificeComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (GetOwner()->HasAuthority())
	{
		StopSpawners();if (Room.IsValid()) { Room->OnRoomMonsterRegistered.RemoveAll(this); Room->OnRoomInitialized.RemoveAll(this); }
		if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(RewardTimer);
		if (IsValid(Chest)) Chest->Destroy();
	}
	for (UStaticMeshComponent* Wisp : Wisps) if (IsValid(Wisp)) Wisp->DestroyComponent();
	for (FWHRitualDeathCue& Cue : DeathCues)
	{
		if (IsValid(Cue.Niagara)) Cue.Niagara->DestroyComponent();
		if (IsValid(Cue.Glow)) Cue.Glow->DestroyComponent();
	}
	for (UWHRitualDebugWidget* Widget : DebugWidgets) if (IsValid(Widget)) Widget->RemoveFromParent();
	DeathCues.Reset();DebugWidgets.Reset();
	Wisps.Reset();Super::EndPlay(Reason);
}

void UWHRoomSacrificeComponent::MulticastDeathVisual_Implementation(FVector_NetQuantize Position,EWHSacrificeDeathResult Result)
{
	if (!GetWorld() || GetNetMode()==NM_DedicatedServer) return;
	const bool Accepted=Result==EWHSacrificeDeathResult::Offering;
	UNiagaraSystem* System=Accepted ? OfferingVFX : NonOfferingVFX;
	if (!System && !DeathGlowMaterial) return;
	const FLinearColor Tint=Accepted ? OfferingColor : NonOfferingColor;
	FWHRitualDeathCue Cue;Cue.Started=GetWorld()->GetTimeSeconds();Cue.bAccepted=Accepted;
	if (System)
	{
		Cue.Niagara=UNiagaraFunctionLibrary::SpawnSystemAtLocation(this,System,Position-FVector(0,0,65),FRotator::ZeroRotator,FVector(.65f),false,false);
		if (Cue.Niagara)
		{
			TArray<FNiagaraVariable> Parameters;System->GetExposedParameters().GetUserParameters(Parameters);
			for (const FNiagaraVariable& Parameter : Parameters)
				if (Parameter.GetType()==FNiagaraTypeDefinition::GetColorDef()) Cue.Niagara->SetVariableLinearColor(Parameter.GetName(),Tint);
			Cue.Niagara->Activate(true);
		}
	}
	if (DeathGlowMaterial)
	{
		Cue.Glow=NewObject<UStaticMeshComponent>(GetOwner());
		Cue.Glow->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
		Cue.Glow->SetCollisionEnabled(ECollisionEnabled::NoCollision);Cue.Glow->SetCastShadow(false);
		Cue.Glow->SetReceivesDecals(false);Cue.Glow->RegisterComponent();Cue.Glow->SetWorldLocation(Position);
		Cue.Glow->SetWorldScale3D(FVector(.8f,.8f,1.1f));
		Cue.Material=Cue.Glow->CreateDynamicMaterialInstance(0,DeathGlowMaterial);
		if (Cue.Material) Cue.Material->SetVectorParameterValue(TEXT("Tint"),Tint);
	}
	DeathCues.Add(Cue);
}

bool UWHRoomSacrificeComponent::IsLocalViewerInRoom(const APawn* Pawn) const
{
	if (!Pawn || !GetOwner()) return false;
	if (const ADungeonRoomBase* OwnerRoom=Cast<ADungeonRoomBase>(GetOwner()))
	{
		const FVector P=OwnerRoom->GetActorTransform().InverseTransformPosition(Pawn->GetActorLocation());
		return P.X>=0.f && P.X<=OwnerRoom->RoomDimensions.Depth && FMath::Abs(P.Y)<=OwnerRoom->RoomDimensions.Width*.5f;
	}
	return FVector::DistSquared2D(Pawn->GetActorLocation(),GetComponentLocation())<=FMath::Square(InitialRadius+1200.f);
}

void UWHRoomSacrificeComponent::SetDebugCounterVisible(bool bEnableCounter)
{
	bShowDebugCounter=bEnableCounter;
	for (UWHRitualDebugWidget* Widget : DebugWidgets) if (Widget) Widget->SetRenderOpacity(bEnableCounter ? 1.f : 0.f);
}

void UWHRoomSacrificeComponent::UpdateDebugWidgets()
{
	// Developer-only overlay: never shown in Shipping builds.
	if (UE_BUILD_SHIPPING || !GetWorld() || !GetWorld()->IsGameWorld() || GetNetMode()==NM_DedicatedServer) return;
	const float Now=GetWorld()->GetTimeSeconds();
	if (Now<NextWidgetScan) return;NextWidgetScan=Now+.5f;
	DebugWidgets.RemoveAll([](UWHRitualDebugWidget* W){ return !IsValid(W); });
	if (!bShowDebugCounter) return;
	for (FConstPlayerControllerIterator It=GetWorld()->GetPlayerControllerIterator();It;++It)
	{
		APlayerController* PC=It->Get();if (!PC || !PC->IsLocalController()) continue;
		bool Found=false;for (UWHRitualDebugWidget* W : DebugWidgets) if (W->GetOwningPlayer()==PC) Found=true;
		if (!Found)
		{
			UWHRitualDebugWidget* Widget=CreateWidget<UWHRitualDebugWidget>(PC,UWHRitualDebugWidget::StaticClass());
			if (Widget) { Widget->SetRitual(this);Widget->AddToPlayerScreen(90);DebugWidgets.Add(Widget); }
		}
	}
}
