#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/BlackboardData.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Object.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TriggerBox.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Misc/ScopeExit.h"
#include "WH/Boss/AI/BTService_WHBoss_FindTarget.h"
#include "WH/Boss/WHBossMonsterBase.h"
#include "WH/Characters/WHCharacter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHBossFindTargetTest, "ProjectWH.Boss.FindTarget.EntryAndRetarget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWHBossFindTargetTest::RunTest(const FString& Parameters)
{
	// WH 캐릭터 컴포넌트는 BeginPlay에서 GameInstance의 메시지 서브시스템을 사용한다.
	UGameInstance* GameInstance = NewObject<UGameInstance>(GEngine);
	GameInstance->InitializeStandalone();
	UWorld* World = GameInstance->GetWorld();
	ON_SCOPE_EXIT
	{
		World->EndPlay(EEndPlayReason::Quit);
		GameInstance->Shutdown();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	World->CreateAISystem();
	World->InitializeActorsForPlay(FURL());
	AGameStateBase* GameState = World->SpawnActor<AGameStateBase>();
	World->SetGameState(GameState);
	GameState->HandleBeginPlay();

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATriggerBox* Area = World->SpawnActor<ATriggerBox>();
	UBoxComponent* Box = CastChecked<UBoxComponent>(Area->GetCollisionComponent());
	Box->SetBoxExtent(FVector(1000.0f));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionResponseToAllChannels(ECR_Ignore);
	Box->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Box->SetGenerateOverlapEvents(true);

	AWHBossMonsterBase* Boss = World->SpawnActor<AWHBossMonsterBase>(
		FVector(3000.0f, 0.0f, 0.0f), FRotator::ZeroRotator, SpawnParams);
	Boss->SetTargetArea(Area);
	AAIController* Controller = World->SpawnActor<AAIController>();
	Controller->Possess(Boss);

	UBlackboardData* Data = NewObject<UBlackboardData>();
	FBlackboardEntry& Entry = Data->Keys.AddDefaulted_GetRef();
	Entry.EntryName = TEXT("TargetActor");
	UBlackboardKeyType_Object* KeyType = NewObject<UBlackboardKeyType_Object>(Data);
	KeyType->BaseClass = AActor::StaticClass();
	Entry.KeyType = KeyType;
	UBlackboardComponent* Blackboard = NewObject<UBlackboardComponent>(Controller);
	Blackboard->RegisterComponent();
	if (!TestTrue(TEXT("Blackboard initialized"), Blackboard->InitializeBlackboard(*Data)))
	{
		return false;
	}

	UBTService_WHBoss_FindTarget* Service = NewObject<UBTService_WHBoss_FindTarget>(Controller);
	const FName TargetKey(TEXT("TargetActor"));
	auto Update = [&]() { Service->UpdateTarget(*Controller, *Blackboard); };
	auto Target = [&]() { return Blackboard->GetValueAsObject(TargetKey); };
	auto MovePlayer = [](AWHCharacter* Player, const FVector& Location)
	{
		Player->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
		Player->GetCapsuleComponent()->UpdateOverlaps();
	};
	auto SpawnPlayer = [&](const FVector& Location)
	{
		APlayerController* PC = World->SpawnActor<APlayerController>();
		if (!PC->PlayerState)
		{
			FActorSpawnParameters StateParams;
			StateParams.Owner = PC;
			PC->SetPlayerState(World->SpawnActor<APlayerState>(StateParams));
		}
		GameState->AddPlayerState(PC->PlayerState);
		AWHCharacter* Player = World->SpawnActor<AWHCharacter>(Location, FRotator::ZeroRotator, SpawnParams);
		Player->GetCapsuleComponent()->SetGenerateOverlapEvents(true);
		Player->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
		PC->Possess(Player);
		Player->GetCapsuleComponent()->UpdateOverlaps();
		return Player;
	};

	Update();
	TestNull(TEXT("No participants means no target"), Target());

	// 생성 순서/명단 순서와 반대로 입장시키고, 두 입장 사이에는 서비스를 실행하지 않는다.
	AWHCharacter* PlayerA = SpawnPlayer(FVector(2500.0f, 0.0f, 100.0f));
	AWHCharacter* PlayerB = SpawnPlayer(FVector(2800.0f, 0.0f, 100.0f));
	AWHCharacter* PlayerC = SpawnPlayer(FVector(3100.0f, 0.0f, 100.0f));
	AWHCharacter* PlayerD = SpawnPlayer(FVector(3400.0f, 0.0f, 100.0f));
	MovePlayer(PlayerB, FVector(300.0f, 0.0f, 100.0f));
	Update();
	TestEqual(TEXT("One entrant out of four is immediately eligible"), Target(), static_cast<UObject*>(PlayerB));

	Blackboard->ClearValue(TargetKey);
	MovePlayer(PlayerA, FVector(-300.0f, 0.0f, 100.0f));
	Update();
	TestEqual(TEXT("Entry order wins over player roster order"), Target(), static_cast<UObject*>(PlayerB));
	Update();
	TestEqual(TEXT("Additional entrant does not replace current target"), Target(), static_cast<UObject*>(PlayerB));

	// 랜덤 요청을 반복해 두 후보 모두 선택 가능하고 이전 타깃도 재선택됨을 확인한다.
	bool bSawA = false;
	bool bSawB = false;
	bool bRepeatedTarget = false;
	for (int32 Attempt = 0; Attempt < 128; ++Attempt)
	{
		UObject* Previous = Target();
		Boss->RequestRandomTargetSelection();
		Update();
		TestTrue(TEXT("Requested random target must be inside"), Target() == PlayerA || Target() == PlayerB);
		bSawA |= Target() == PlayerA;
		bSawB |= Target() == PlayerB;
		bRepeatedTarget |= Target() == Previous;
		UObject* Selected = Target();
		Update();
		TestEqual(TEXT("Request is consumed once"), Target(), Selected);
	}
	TestTrue(TEXT("Both entrants can be selected"), bSawA && bSawB);
	TestTrue(TEXT("Previous target can be selected again"), bRepeatedTarget);

	MovePlayer(PlayerA, FVector(2500.0f, 0.0f, 100.0f));
	Update();
	TestEqual(TEXT("Only remaining entrant becomes target"), Target(), static_cast<UObject*>(PlayerB));
	Boss->RequestRandomTargetSelection();
	Update();
	TestEqual(TEXT("Single candidate can be reselected"), Target(), static_cast<UObject*>(PlayerB));

	MovePlayer(PlayerA, FVector(-300.0f, 0.0f, 100.0f));
	PlayerB->HandleDeath();
	Update();
	TestEqual(TEXT("Dead target is replaced"), Target(), static_cast<UObject*>(PlayerA));
	PlayerA->GetPlayerState()->SetIsInactive(true);
	Update();
	TestNull(TEXT("Inactive candidate is excluded"), Target());
	PlayerA->GetPlayerState()->SetIsInactive(false);
	Update();
	TestEqual(TEXT("Valid candidate can be reacquired"), Target(), static_cast<UObject*>(PlayerA));
	MovePlayer(PlayerA, FVector(2500.0f, 0.0f, 100.0f));
	Update();
	TestNull(TEXT("No living candidates clears target"), Target());

	// 다음 서비스 틱 전에 C, D가 연달아 진입해도 C가 우선이다.
	MovePlayer(PlayerC, FVector(300.0f, 0.0f, 100.0f));
	MovePlayer(PlayerD, FVector(-300.0f, 0.0f, 100.0f));
	Update();
	TestEqual(TEXT("Two entries between ticks preserve event order"), Target(), static_cast<UObject*>(PlayerC));
	MovePlayer(PlayerC, FVector(3100.0f, 0.0f, 100.0f));
	MovePlayer(PlayerC, FVector(300.0f, 0.0f, 100.0f));
	Blackboard->ClearValue(TargetKey);
	Update();
	TestEqual(TEXT("Re-entry goes to back of entry order"), Target(), static_cast<UObject*>(PlayerD));
	Boss->SetTargetArea(nullptr);
	Update();
	TestNull(TEXT("Missing area clears target"), Target());

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

