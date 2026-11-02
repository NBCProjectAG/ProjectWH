#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "WHRoomSacrificeComponent.h"
#include "WHSacrificeChest.h"
#include "WHSacrificeChestInteractionComponent.h"
#include "WHSacrificeParticipantComponent.h"
#include "WH/PCG/WHRoomComponent.h"
#include "WH/PCG/WHRoomClearRule.h"
#include "WH/PCG/WHRoomMonsterSpawnerComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "Components/DungeonContentZoneComponent.h"
#include "Generation/DungeonContentSet.h"
#include "WH/Interaction/WHLootComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/UnrealType.h"

namespace
{
 UDataTable* TestProfiles()
 {
  UDataTable* Table=NewObject<UDataTable>();
  Table->RowStruct=FWHLootTableRowStruct::StaticStruct();
  FWHLootTableRowStruct Row;
  Row.GoldMin=1;Row.GoldMax=1;
  Table->AddRow(TEXT("Fallback"),Row);
  Row.GoldMin=2;Row.GoldMax=2;Table->AddRow(TEXT("Fast"),Row);
  Row.GoldMin=3;Row.GoldMax=3;Table->AddRow(TEXT("Slow"),Row);
  return Table;
 }
 FDataTableRowHandle Profile(UDataTable* Table,FName Name)
 { FDataTableRowHandle H;H.DataTable=Table;H.RowName=Name;return H; }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHSacrificeSettingsTest,"ProjectWH.Sacrifice.BoundsFiltersAndRewards",
 EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FWHSacrificeSettingsTest::RunTest(const FString& Parameters)
{
 UWHRoomSacrificeComponent* Ritual=NewObject<UWHRoomSacrificeComponent>();
 Ritual->InitialRadius=1000;Ritual->FinalRadius=100;Ritual->RequiredSacrifices=4;
 TestEqual(TEXT("Initial editable radius"),Ritual->GetCurrentRadius(),1000.f);
 Ritual->SacrificeCount=2;
 TestEqual(TEXT("Half the goal shrinks halfway"),Ritual->GetCurrentRadius(),550.f);
 TestTrue(TEXT("Inside XY boundary included"),Ritual->IsInsideCircle(FVector(550,0,0)));
 TestFalse(TEXT("Outside XY boundary excluded"),Ritual->IsInsideCircle(FVector(550.1,0,0)));
 TestFalse(TEXT("Different floor excluded"),Ritual->IsInsideCircle(FVector(0,0,251)));
 Ritual->SacrificeCount=4;TestEqual(TEXT("Final editable radius"),Ritual->GetCurrentRadius(),100.f);
 UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);
 ON_SCOPE_EXIT { World->DestroyWorld(false); };
 AActor* Actor=World->SpawnActor<AActor>();
 TestFalse(TEXT("Empty eligibility never sacrifices everything"),Ritual->IsEligibleActor(Actor));
 Ritual->EligibleActorClasses={AActor::StaticClass()};
 Ritual->RequiredActorTags={TEXT("Offering")};
 TestFalse(TEXT("Class alone does not bypass required tag"),Ritual->IsEligibleActor(Actor));
 Actor->Tags.Add(TEXT("Offering"));TestTrue(TEXT("Class plus tags accepted"),Ritual->IsEligibleActor(Actor));
 Ritual->EligibleActorClasses={APawn::StaticClass()};TestFalse(TEXT("Wrong class rejected"),Ritual->IsEligibleActor(Actor));
 Ritual->EligibleActorClasses={AActor::StaticClass()};
 UDataTable* Table=TestProfiles();
 Ritual->FallbackLootProfile=Profile(Table,TEXT("Fallback"));Ritual->FallbackGrade=TEXT("Default");
 FWHRitualRewardRule Slow;Slow.WithinSeconds=90;Slow.Grade=TEXT("Slow");Slow.LootProfile=Profile(Table,TEXT("Slow"));
 FWHRitualRewardRule Fast;Fast.WithinSeconds=30;Fast.Grade=TEXT("Fast");Fast.LootProfile=Profile(Table,TEXT("Fast"));
 Ritual->RewardRules={Slow,Fast};
 FDataTableRowHandle Result;FName Grade;FString Reason;
 TestTrue(TEXT("Unsorted tiers validate"),Ritual->ValidateSettings(Reason));
 TestTrue(TEXT("Select exact time threshold"),Ritual->SelectReward(30,Result,Grade));
 TestEqual(TEXT("Inclusive tightest tier wins"),Grade,FName(TEXT("Fast")));
 Ritual->SelectReward(30.01f,Result,Grade);TestEqual(TEXT("Next tier beyond boundary"),Grade,FName(TEXT("Slow")));
 Ritual->SelectReward(91,Result,Grade);TestEqual(TEXT("Over all thresholds uses fallback"),Result.RowName,FName(TEXT("Fallback")));
 TestFalse(TEXT("Invalid time rejected"),Ritual->SelectReward(-1,Result,Grade));
 Ritual->RewardRules.Add(Fast);TestFalse(TEXT("Duplicate thresholds rejected"),Ritual->ValidateSettings(Reason));
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHSacrificeSpawnerSettingsTest,"ProjectWH.Sacrifice.SpawnerSettings",
 EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FWHSacrificeSpawnerSettingsTest::RunTest(const FString& Parameters)
{
 UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);
 ON_SCOPE_EXIT { World->DestroyWorld(false); };
 AActor* Owner=World->SpawnActor<AActor>();
 UWHRoomSacrificeComponent* Ritual=NewObject<UWHRoomSacrificeComponent>(Owner);Owner->AddInstanceComponent(Ritual);
 Ritual->EligibleActorClasses={AWHMonsterCharacterBase::StaticClass()};
 Ritual->FallbackLootProfile=Profile(TestProfiles(),TEXT("Fallback"));Ritual->RequiredSacrifices=2;
 UWHRoomMonsterSpawnerComponent* Spawner=NewObject<UWHRoomMonsterSpawnerComponent>(Owner,TEXT("RitualSpawner"));Owner->AddInstanceComponent(Spawner);
 Spawner->bSpawnOnRoomStart=false;Spawner->MonsterSet=NewObject<UDungeonContentSet>(Owner);
 FDungeonContentPoolEntryStruct MonsterEntry;MonsterEntry.ContentClass=AWHMonsterCharacterBase::StaticClass();Spawner->MonsterSet->Entries.Add(MonsterEntry);
 UDungeonContentZoneComponent* Zone=NewObject<UDungeonContentZoneComponent>(Owner,TEXT("RitualZone"));Owner->AddInstanceComponent(Zone);
 Zone->ComponentTags.Add(TEXT("RitualSpawn"));Spawner->ZoneTag=TEXT("RitualSpawn");
 FWHRitualSpawnerStart Entry;Entry.SpawnerComponentName=Spawner->GetFName();Ritual->SpawnerSchedule={Entry};
 FString Reason;
 TestFalse(TEXT("One finite monster cannot meet a goal of two"),Ritual->ValidateSettings(Reason));
 TestTrue(TEXT("Capacity rejection explains the goal"),Reason.Contains(TEXT("sacrifice goal is 2")));
 Spawner->RepeatInterval=6.f;Spawner->MaxWaveCount=2;
 TestTrue(TEXT("Two finite waves can meet the goal"),Ritual->ValidateSettings(Reason));
 Spawner->RepeatInterval=0.f;Spawner->MaxWaveCount=100;
 TestFalse(TEXT("Wave limit without repetition still produces only one wave"),Ritual->ValidateSettings(Reason));
 Spawner->MaxSpawnCount=4;Spawner->MaxLivingMonsters=1;
 TestFalse(TEXT("Living limit caps a single wave's possible offerings"),Ritual->ValidateSettings(Reason));
 Spawner->RepeatInterval=6.f;Spawner->MaxWaveCount=0;
 TestTrue(TEXT("Unlimited repetition supports the goal despite a living cap"),Ritual->ValidateSettings(Reason));
 Ritual->SpawnerSchedule[0].SpawnerComponentName=TEXT("MissingSpawner");
 TestFalse(TEXT("Unknown spawner name rejected"),Ritual->ValidateSettings(Reason));
 Ritual->SpawnerSchedule={Entry,Entry};TestFalse(TEXT("Duplicate schedule rejected"),Ritual->ValidateSettings(Reason));
 Ritual->SpawnerSchedule={Entry};Ritual->SpawnerSchedule[0].StartDelay=-1;
 TestFalse(TEXT("Negative start delay rejected"),Ritual->ValidateSettings(Reason));
 Ritual->SpawnerSchedule={Entry};Spawner->ZoneTag=TEXT("MissingTag");
 TestFalse(TEXT("Missing zone tag rejected"),Ritual->ValidateSettings(Reason));
 Spawner->ZoneTag=TEXT("RitualSpawn");Spawner->ZoneComponentName=TEXT("MissingZone");
 TestFalse(TEXT("Missing zone name rejected"),Ritual->ValidateSettings(Reason));
 Spawner->ZoneComponentName=Zone->GetFName();Zone->Category=EDungeonContentCategoryType::Trap;
 TestFalse(TEXT("Non-monster zone rejected"),Ritual->ValidateSettings(Reason));Zone->Category=EDungeonContentCategoryType::Monster;
 Spawner->MonsterSet->Entries[0].ContentClass=AActor::StaticClass();
 TestFalse(TEXT("Non-monster class rejected"),Ritual->ValidateSettings(Reason));
 Spawner->MonsterSet->Entries[0].ContentClass=AWHMonsterCharacterBase::StaticClass();
 Ritual->EligibleActorClasses={APawn::StaticClass()};Ritual->bIncludeChildClasses=false;
 TestFalse(TEXT("Unbounded but ineligible monsters do not meet the goal"),Ritual->ValidateSettings(Reason));
 Ritual->bIncludeChildClasses=true;TestTrue(TEXT("Eligible subclass repetition is accepted"),Ritual->ValidateSettings(Reason));
 Spawner->MinSpawnCount=5;Spawner->MaxSpawnCount=1;
 TestFalse(TEXT("Inverted count range rejected"),Ritual->ValidateSettings(Reason));Spawner->MinSpawnCount=1;
 Spawner->MinSpawnCount=0;Spawner->MaxSpawnCount=0;
 TestFalse(TEXT("Zero-capacity spawner cannot supply the goal even with unlimited waves"),Ritual->ValidateSettings(Reason));Spawner->MinSpawnCount=1;Spawner->MaxSpawnCount=1;
 Spawner->bSpawnOnRoomStart=true;TestFalse(TEXT("Room auto-start conflicts with ritual schedule"),Ritual->ValidateSettings(Reason));Spawner->bSpawnOnRoomStart=false;
 TestTrue(TEXT("Restored default ritual spawner is valid"),Ritual->ValidateSettings(Reason));
 UWHRoomMonsterSpawnerComponent* Optional=NewObject<UWHRoomMonsterSpawnerComponent>(Owner,TEXT("OptionalArcherSpawner"));Owner->AddInstanceComponent(Optional);
 Optional->bSpawnOnRoomStart=false;Optional->MonsterSet=Spawner->MonsterSet;Optional->ZoneTag=Spawner->ZoneTag;
 Optional->MinSpawnCount=0;Optional->MaxSpawnCount=0;Optional->RepeatInterval=6.f;
 FWHRitualSpawnerStart OptionalEntry;OptionalEntry.SpawnerComponentName=Optional->GetFName();Ritual->SpawnerSchedule.Add(OptionalEntry);
 TestTrue(TEXT("Optional spawner can be disabled with zero counts when another supplies offerings"),Ritual->ValidateSettings(Reason));
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHSacrificeChestPlacementTest,"ProjectWH.Sacrifice.ChestSpawnsAfterRoomPlacement",
 EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FWHSacrificeChestPlacementTest::RunTest(const FString& Parameters)
{
 UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);
 GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
 ON_SCOPE_EXIT { GEngine->DestroyWorldContext(World);World->DestroyWorld(false); };
 World->InitializeActorsForPlay(FURL());
 AActor* Owner=World->SpawnActor<AActor>();
 USceneComponent* Root=NewObject<USceneComponent>(Owner);Owner->AddInstanceComponent(Root);Owner->SetRootComponent(Root);Root->RegisterComponent();
 UWHRoomComponent* Room=NewObject<UWHRoomComponent>(Owner);Owner->AddInstanceComponent(Room);Room->RegisterComponent();
 UWHRoomSacrificeComponent* Ritual=NewObject<UWHRoomSacrificeComponent>(Owner);
 Owner->AddInstanceComponent(Ritual);Ritual->SetupAttachment(Root);Ritual->RegisterComponent();
 Owner->DispatchBeginPlay();
 TestNull(TEXT("Chest is not spawned at the room's temporary position"),Ritual->Chest.Get());
 const FVector FinalPosition(5000.f, 2000.f, 100.f);
 Owner->SetActorLocation(FinalPosition);
 Room->InitRoom(true,{});
 if (!TestNotNull(TEXT("Chest spawns after room placement"),Ritual->Chest.Get())) return false;
 TestTrue(TEXT("Chest uses the placed room location"),Ritual->Chest->GetActorLocation().Equals(Ritual->GetComponentLocation(),.1f));
 TestTrue(TEXT("Chest is outside the temporary start location"),Ritual->Chest->GetActorLocation().Equals(FinalPosition,.1f));
 AWHSacrificeChest* FirstChest=Ritual->Chest;
 Room->InitRoom(true,{});
 TestTrue(TEXT("Reinitializing does not duplicate the chest"),Ritual->Chest==FirstChest);
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHSacrificeLifecycleTest,"ProjectWH.Sacrifice.ServerLifecycleAndLootGate",
 EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FWHSacrificeLifecycleTest::RunTest(const FString& Parameters)
{
 UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);
 GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
 ON_SCOPE_EXIT { GEngine->DestroyWorldContext(World);World->DestroyWorld(false); };
 World->InitializeActorsForPlay(FURL());
 AActor* Owner=World->SpawnActor<AActor>();
 USceneComponent* Root=NewObject<USceneComponent>(Owner);Owner->AddInstanceComponent(Root);Owner->SetRootComponent(Root);Root->RegisterComponent();
 UWHRoomComponent* Room=NewObject<UWHRoomComponent>(Owner);Owner->AddInstanceComponent(Room);Room->RegisterComponent();
 FObjectPropertyBase* Rule=FindFProperty<FObjectPropertyBase>(UWHRoomComponent::StaticClass(),TEXT("ClearRule"));
 Rule->SetObjectPropertyValue_InContainer(Room,NewObject<UWHRoomClearRule_Manual>(Room));
 UWHRoomSacrificeComponent* Ritual=NewObject<UWHRoomSacrificeComponent>(Owner);
 Owner->AddInstanceComponent(Ritual);Ritual->SetupAttachment(Root);Ritual->RegisterComponent();
 USceneComponent* Preview=NewObject<USceneComponent>(Owner,TEXT("SacrificeChestPreview"));
 Owner->AddInstanceComponent(Preview);Preview->SetupAttachment(Root);Preview->RegisterComponent();
 Preview->SetRelativeLocation(FVector(0,0,-43.f));
 Preview->SetRelativeRotation(FRotator(0,37.f,0));
 Ritual->RequiredSacrifices=2;Ritual->EligibleActorClasses={AActor::StaticClass()};Ritual->RequiredActorTags={TEXT("Offering")};
 Ritual->FallbackLootProfile=Profile(TestProfiles(),TEXT("Fallback"));
 Ritual->ChestTransitionDuration=.1f;
 Owner->DispatchBeginPlay();Room->InitRoom(true,{});Room->StartRoom();
 AWHSacrificeChest* Chest=Ritual->Chest;
 if (!TestNotNull(TEXT("One persistent chest exists before ritual"),Chest)) return false;
 TestTrue(TEXT("Chest uses the split vintage base"),Chest->Mesh->GetStaticMesh()==Chest->ClosedBaseMesh);
 TestTrue(TEXT("Chest uses the matching hinged lid"),Chest->LidMesh->GetStaticMesh()==Chest->ClosedLidMesh);
 TestFalse(TEXT("Chest base excludes the circle decal"),Chest->Mesh->bReceivesDecals);
 TestFalse(TEXT("Chest lid excludes the circle decal"),Chest->LidMesh->bReceivesDecals);
 TestTrue(TEXT("Lid uses its two-sided material"),Chest->LidMesh->GetMaterial(0)==Chest->LidMaterial);
 TestTrue(TEXT("Chest lid rises from the rear hinge"),FRotator(0,0,Chest->LidOpenAngle).RotateVector(FVector(0,1,0)).Z>0.f);
 TestTrue(TEXT("Spawned chest mesh follows the room preview height"),Chest->Mesh->GetComponentLocation().Equals(Preview->GetComponentLocation(),.1f));
 TestTrue(TEXT("Spawned chest mesh follows the room preview rotation"),Chest->Mesh->GetComponentQuat().Equals(Preview->GetComponentQuat(),.001f));
 // The prompt must read current state even when the component's tick is disabled.
 Chest->Interaction->SetComponentTickEnabled(false);
 const UWHInteractableComponent* PromptSource=Chest->Interaction;
 TestEqual(TEXT("Waiting chest prompt starts the ritual"),PromptSource->GetInteractionText().ToString(),FString(TEXT("의식 시작")));
 TestFalse(TEXT("No reward before ritual"),Chest->Interaction->IsLootable());
 APawn* Player=World->SpawnActor<APawn>();Player->SetActorLocation(FVector(200,0,0));
 TestTrue(TEXT("Start interaction is available"),Chest->Interaction->CanInteract(Player));
 FWHRitualSpawnerStart Missing;Missing.SpawnerComponentName=TEXT("MissingSpawner");Ritual->SpawnerSchedule={Missing};
 AddExpectedError(TEXT("component does not exist on this room"),EAutomationExpectedErrorFlags::Contains,1);
 TestFalse(TEXT("Invalid spawner prevents start before hiding the chest"),Ritual->TryStart(Player));
 TestEqual(TEXT("Invalid configuration retains Waiting state"),Ritual->State,EWHSacrificeState::Waiting);
 TestTrue(TEXT("Invalid start preserves the existing chest"),Ritual->Chest==Chest);
 Ritual->SpawnerSchedule.Reset();
 Chest->Interaction->Interact(Player);
 TestEqual(TEXT("First interaction starts ritual"),Ritual->State,EWHSacrificeState::Running);
 TestFalse(TEXT("Duplicate interaction cannot restart"),Ritual->TryStart(Player));
 const auto Offer=[&](FVector Position,bool Eligible)
 {
  AActor* Offering=World->SpawnActor<AActor>();
  USceneComponent* OfferingRoot=NewObject<USceneComponent>(Offering);Offering->SetRootComponent(OfferingRoot);Offering->AddInstanceComponent(OfferingRoot);OfferingRoot->RegisterComponent();
  Offering->SetActorLocation(Position);if (Eligible) Offering->Tags.Add(TEXT("Offering"));
  UWHLootComponent* Loot=NewObject<UWHLootComponent>(Offering);Offering->AddInstanceComponent(Loot);Loot->RegisterComponent();
  Room->RegisterRoomMonster(Offering);
  TestTrue(TEXT("Registered participant loot suppressed before death"),Loot->IsLootSuppressed());
  TestFalse(TEXT("Suppressed reward activation rejected"),Loot->ActivateLootFromProfile(Ritual->FallbackLootProfile));
  UWHSacrificeParticipantComponent* Adapter=Offering->FindComponentByClass<UWHSacrificeParticipantComponent>();
  Adapter->ReportSacrificeEvent();Adapter->ReportSacrificeEvent();
  return Offering;
 };
 Offer(FVector(2000,0,0),true);TestEqual(TEXT("Outside death = zero additional sacrifices"),Ritual->SacrificeCount,0);
 Offer(FVector::ZeroVector,false);TestEqual(TEXT("Wrong target contributes zero"),Ritual->SacrificeCount,0);
 Offer(FVector::ZeroVector,true);TestEqual(TEXT("Inside death counted exactly once"),Ritual->SacrificeCount,1);
 Offer(FVector::ZeroVector,true);TestEqual(TEXT("Goal reached"),Ritual->SacrificeCount,2);
 TestEqual(TEXT("Completion latches before finishing deaths"),Ritual->State,EWHSacrificeState::Completing);
 TestTrue(TEXT("Chest actor identity retained while completing"),Ritual->Chest==Chest);
 TestFalse(TEXT("No loot during return transition"),Chest->Interaction->IsLootable());
 Offer(FVector::ZeroVector,true);TestEqual(TEXT("Finishing deaths cannot add more"),Ritual->SacrificeCount,2);
 // TimerManager deliberately advances once per engine frame, even in a synthetic test world.
 {
  TGuardValue<uint64> RestoreFrameCounter(GFrameCounter,GFrameCounter);
  for (int I=0;I<20;++I) { ++GFrameCounter;World->Tick(LEVELTICK_All,.02f); }
 }
 TestEqual(TEXT("Reward ready only after return"),Ritual->State,EWHSacrificeState::RewardReady);
 TestEqual(TEXT("Same chest prompt changes immediately to claim reward without a tick"),PromptSource->GetInteractionText().ToString(),FString(TEXT("보상 획득")));
 TestTrue(TEXT("Same chest now lootable"),Chest->Interaction->IsLootable());
 TestFalse(TEXT("Cannot re-roll/unlock chest twice"),Chest->Interaction->ActivateLootFromProfile(Ritual->FallbackLootProfile));
 TestEqual(TEXT("Room clears after reward unlock"),Room->GetRoomState(),EWHRoomStateType::Cleared);
 AActor* Normal=World->SpawnActor<AActor>();
 UWHLootComponent* NormalLoot=NewObject<UWHLootComponent>(Normal);Normal->AddInstanceComponent(NormalLoot);NormalLoot->RegisterComponent();
 TestFalse(TEXT("Other rooms/default loot unaffected"),NormalLoot->IsLootSuppressed());
 TestTrue(TEXT("Ordinary loot still unlocks"),NormalLoot->ActivateLootFromProfile(Ritual->FallbackLootProfile));
 Owner->Destroy();TestFalse(TEXT("Room removal cleans persistent chest"),IsValid(Chest));
 return true;
}
#endif
