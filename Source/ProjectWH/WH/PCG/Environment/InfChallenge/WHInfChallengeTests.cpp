#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "WHRoomInfChallengeComponent.h"
#include "WHInfChallengeActors.h"
#include "WHInfVillageExitComponent.h"
#include "WH/PCG/WHRoomMonsterSpawnerComponent.h"
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHInfRewardTest,"ProjectWH.InfChallenge.RewardAndWaveBoundaries",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FWHInfRewardTest::RunTest(const FString& Parameters)
{
	const TArray<bool> Completed={true,true,false,true,false};
	TestEqual(TEXT("Nonconsecutive kills count independently"),UWHRoomInfChallengeComponent::CountCompleted(Completed,EWHInfClearedCountType::EachWave),3);
	TestEqual(TEXT("Consecutive progress stops at the first gap"),UWHRoomInfChallengeComponent::CountCompleted(Completed,EWHInfClearedCountType::Consecutive),2);
	auto* Challenge=NewObject<UWHRoomInfChallengeComponent>();
	FWHInfRewardStruct High;High.MinClearedWaves=7;High.Grade=TEXT("Perfect");
	FWHInfRewardStruct Base;Base.MinClearedWaves=0;Base.Grade=TEXT("Survival");
	FWHInfRewardStruct Mid;Mid.MinClearedWaves=3;Mid.Grade=TEXT("Good");
	Challenge->RewardRules={High,Base,Mid};Challenge->AllClearedReward.Grade=TEXT("Legendary");
	FWHInfRewardStruct Result;
	TestTrue(TEXT("Survival result available without kills"),Challenge->SelectReward(Result));TestEqual(TEXT("Zero selects Survival"),Result.Grade,FName(TEXT("Survival")));
	Challenge->ClearedWaveCount=3;Challenge->SelectReward(Result);TestEqual(TEXT("Inclusive threshold independent of array order"),Result.Grade,FName(TEXT("Good")));
	Challenge->ClearedWaveCount=7;Challenge->SelectReward(Result);TestEqual(TEXT("Seven selects Perfect"),Result.Grade,FName(TEXT("Perfect")));
	Challenge->bAllWavesCleared=true;Challenge->SelectReward(Result);TestEqual(TEXT("All cleared overrides ordinary tier"),Result.Grade,FName(TEXT("Legendary")));
	Challenge->bChallengeAborted=true;TestFalse(TEXT("Aborted spawn cannot grant Legendary"),Challenge->SelectReward(Result));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHInfChestGateTest,"ProjectWH.InfChallenge.PersonalRewardGate",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FWHInfChestGateTest::RunTest(const FString& Parameters)
{
	UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Chest=World->SpawnActor<AWHInfChallengeChest>();
	auto* PS=World->SpawnActor<APlayerState>();
	TestFalse(TEXT("Chest starts locked"),Chest->Loot->IsLootable());
	TestFalse(TEXT("Null instigator cannot loot"),Chest->Loot->CanInteract(nullptr));
	Chest->Loot->Interact(nullptr);TestTrue(TEXT("Rejected interaction does not change local-open record"),Chest->OpenedPlayers.IsEmpty());
	auto* Table=NewObject<UDataTable>();Table->RowStruct=FWHLootTableRowStruct::StaticStruct();
	FWHLootTableRowStruct Gold;Gold.GoldMin=10;Gold.GoldMax=10;Table->AddRow(TEXT("Reward"),Gold);
	FDataTableRowHandle Profile;Profile.DataTable=Table;Profile.RowName=TEXT("Reward");
	TestTrue(TEXT("Prepared reward unlocks exactly once"),Chest->ActivateReward(Profile,TEXT("Survival")));
	TestFalse(TEXT("Second activation cannot reroll"),Chest->ActivateReward(Profile,TEXT("Legendary")));
	Chest->MarkOpened(PS);Chest->MarkOpened(PS);TestEqual(TEXT("Duplicate open is idempotent"),Chest->OpenedPlayers.Num(),1);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHInfVillageCountTest,"ProjectWH.InfChallenge.PerVillageCountsAndEarlyAdvance",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FWHInfVillageCountTest::RunTest(const FString& Parameters)
{
	UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Room=World->SpawnActor<AActor>();
	auto* Challenge=NewObject<UWHRoomInfChallengeComponent>(Room); Room->AddInstanceComponent(Challenge); Challenge->RegisterComponent();
	for (int32 I=0;I<4;++I)
	{
		auto* Exit=NewObject<UWHInfVillageExitComponent>(Room); Room->AddInstanceComponent(Exit); Exit->RegisterComponent();
	}
	for (const auto& Wave:Challenge->Waves) for (FName Name:Wave.SpawnerComponentNames)
	{
		if (FindObjectFast<UWHRoomMonsterSpawnerComponent>(Room,Name)) continue;
		auto* Spawner=NewObject<UWHRoomMonsterSpawnerComponent>(Room,Name); Room->AddInstanceComponent(Spawner); Spawner->RegisterComponent();
		Spawner->MinSpawnCount=Spawner->MaxSpawnCount=1;
	}
	int32 Total=0;
	for (int32 Wave=0;Wave<8;++Wave)
	{
		TestEqual(FString::Printf(TEXT("Wave %d has one of each active type at every hut"),Wave+1),Challenge->GetWaveTargetCount(Wave),4*(Wave+1));
		Total+=Challenge->GetWaveTargetCount(Wave);
	}
	TestEqual(TEXT("Eight waves without kills create 144 in total"),Total,144);
	TestTrue(TEXT("ClearOrTimer advances immediately when all live monsters are dead"),UWHRoomInfChallengeComponent::ShouldAdvanceWave(EWHInfWaveAdvanceType::ClearOrTimer,true,false));
	TestTrue(TEXT("ClearOrTimer also advances when the timer expires"),UWHRoomInfChallengeComponent::ShouldAdvanceWave(EWHInfWaveAdvanceType::ClearOrTimer,false,true));
	TestFalse(TEXT("A living wave before the interval must wait"),UWHRoomInfChallengeComponent::ShouldAdvanceWave(EWHInfWaveAdvanceType::ClearOrTimer,false,false));
	TestFalse(TEXT("Timer-only intentionally waits after early kills"),UWHRoomInfChallengeComponent::ShouldAdvanceWave(EWHInfWaveAdvanceType::OnTimer,true,false));
	return true;
}
#endif
