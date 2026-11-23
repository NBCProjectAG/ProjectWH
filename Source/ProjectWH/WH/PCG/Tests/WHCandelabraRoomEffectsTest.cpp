#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "WH/PCG/WHRoomComponent.h"

#include "Components/ChildActorComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FWHCandelabraRoomEffectsTest,
	"ProjectWH.Room.CandelabraEffects",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWHCandelabraRoomEffectsTest::RunTest(const FString& Parameters)
{
	UClass* CandleClass = LoadClass<AActor>(nullptr,
		TEXT("/Game/WH/Maps/Environment/Villige/BP_Candelabra.BP_Candelabra_C"));
	if (!TestNotNull(TEXT("Candelabra Blueprint"), CandleClass))
	{
		return false;
	}

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};
	World->InitializeActorsForPlay(FURL());

	AActor* Room = World->SpawnActor<AActor>();
	USceneComponent* Root = NewObject<USceneComponent>(Room);
	Room->SetRootComponent(Root);
	Root->RegisterComponent();
	UChildActorComponent* Child = NewObject<UChildActorComponent>(Room);
	Child->SetupAttachment(Root);
	Child->SetChildActorClass(CandleClass);
	Child->RegisterComponent();
	AActor* Candelabra = Child->GetChildActor();
	if (!TestNotNull(TEXT("Room child candelabra"), Candelabra))
	{
		return false;
	}
	UPointLightComponent* Light = Candelabra->FindComponentByClass<UPointLightComponent>();
	if (!TestNotNull(TEXT("Candelabra point light"), Light))
	{
		return false;
	}

	const auto CheckState = [this, Candelabra, Light](bool bActive)
	{
		TArray<UStaticMeshComponent*> Meshes;
		Candelabra->GetComponents(Meshes);
		int32 CandleCount = 0;
		for (UStaticMeshComponent* Component : Meshes)
		{
			const UStaticMesh* Mesh = Component->GetStaticMesh();
			if (Mesh && Mesh->GetPathName().StartsWith(TEXT("/Game/Fab/GameReadyCandles/Meshes/SM_Candle_")))
			{
				++CandleCount;
				TestEqual(TEXT("Flame mesh matches room state"),
					Mesh->GetName().EndsWith(TEXT("_NoFlame")), !bActive);
			}
		}
		TestEqual(TEXT("All five wax meshes remain"), CandleCount, 5);
		TestEqual(TEXT("Point light matches room state"), Light->IsVisible(), bActive);
	};

	UWHRoomComponent::SetCaveTorchEffectsActive(Room, false);
	CheckState(false);
	UWHRoomComponent::SetCaveTorchEffectsActive(Room, true, false);
	CheckState(false);
	UWHRoomComponent::SetCaveTorchEffectsActive(Room, true, true);
	CheckState(true);
	UWHRoomComponent::SetCaveTorchEffectsActive(Room, false);
	CheckState(false);
	Room->Destroy();
	return true;
}

#endif
