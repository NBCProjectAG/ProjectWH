#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WHBossFallingRock.h"
#include "WHChampionCombatComponent.h"
#include "WH/PCG/WHRoomComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "Misc/ScopeExit.h"
#include "Misc/PackageName.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHBossFallingRockTest,
    "ProjectWH.Monster.Boss.FallingRock", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWHBossFallingRockTest::RunTest(const FString& Parameters)
{
    UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    ON_SCOPE_EXIT { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); };
    World->InitializeActorsForPlay(FURL());
    World->BeginPlay();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Owner=World->SpawnActor<AActor>(Spawn);
    auto* Room=NewObject<UWHRoomComponent>(Owner);Owner->AddInstanceComponent(Room);Room->RegisterComponent();
    Room->InitRoom(true,{});Room->ConfigureManualClearRule();Owner->DispatchBeginPlay();Room->StartRoom();
    auto* Boss=World->SpawnActor<AActor>(Spawn);
    auto* Combat=NewObject<UWHChampionCombatComponent>(Boss);Boss->AddInstanceComponent(Combat);Combat->RegisterComponent();
    auto* Other=World->SpawnActor<AActor>(Spawn);
    auto Advance=[&](float Seconds) { for(int32 I=0;I<FMath::CeilToInt(Seconds*60);++I) { ++GFrameCounter; World->Tick(LEVELTICK_All,1.f/60); } };
    auto MakeRock=[&](const TCHAR* Suffix,FVector Location) {
        FString Path=FString(TEXT("/Game/WH/Monster/BP/Boss/Rockfall/BP_BossFallingRock_"))+Suffix;
        UClass* Class=LoadClass<AWHBossFallingRock>(nullptr,*(Path+TEXT(".")+FPackageName::GetLongPackageAssetName(Path)+TEXT("_C")));
        if(!Class) return static_cast<AWHBossFallingRock*>(nullptr);
        Spawn.Owner=Owner;
        auto* Rock=World->SpawnActor<AWHBossFallingRock>(Class,Location,FRotator::ZeroRotator,Spawn);
        for(const FName Name:{FName("WarningDuration"),FName("FallDuration")})
            FindFProperty<FFloatProperty>(Class,Name)->SetPropertyValue_InContainer(Rock,.1f);
        Rock->DispatchBeginPlay();Rock->BindToRoom(Room);Rock->StartTrap();return Rock;
    };
    auto CountDebris=[&]() { int32 Count=0;for(TActorIterator<AActor> It(World);It;++It) if(It->FindComponentByClass<UGeometryCollectionComponent>()) ++Count;return Count; };
    // 실제 BP를 불러와 착지 파괴형과 지형형이 서로 다르게 끝나는지 확인한다.
    auto* Impact=MakeRock(TEXT("DamageOnly"),FVector(2000,0,0));
    auto* Terrain=MakeRock(TEXT("Terrain"),FVector(4000,0,0));
    if(!TestNotNull(TEXT("착지형 BP"),Impact)||!TestNotNull(TEXT("지형형 BP"),Terrain)) return false;
    TestEqual(TEXT("두 메시 모두 파쇄 에셋 연결"),Terrain->FracturedMeshes.Num(),2);
    Advance(.5f);
    TestTrue(TEXT("착지형은 착지 후 제거"),!IsValid(Impact)||Impact->IsActorBeingDestroyed());
    TestEqual(TEXT("지형형은 착지 후 남음"),Terrain->GetRockState(),EWHRockfallStateType::Solid);
    TestFalse(TEXT("일반 공격에는 유지"),Terrain->NotifyAttackHit(Other,FVector::ZeroVector,FVector::ForwardVector));
    TestTrue(TEXT("보스 공격에는 파괴"),Terrain->NotifyAttackHit(Boss,FVector::ZeroVector,FVector::ForwardVector));
    TestFalse(TEXT("한 번 깨진 낙석 중복 파괴 방지"),Terrain->NotifyAttackHit(Boss,FVector::ZeroVector,FVector::ForwardVector));
    TestEqual(TEXT("두 낙석의 Chaos 파편 생성"),CountDebris(),2);
    Advance(3.f);
    TestEqual(TEXT("수명 종료 후 파편 제거"),CountDebris(),0);
    // 보스 몸에 떨어지는 경우는 착지까지 기다리지 않고 낙하 중 깨져야 한다.
    auto* Body=NewObject<UCapsuleComponent>(Boss);Boss->SetRootComponent(Body);Boss->AddInstanceComponent(Body);
    Body->SetCapsuleSize(100.f,200.f);Body->SetCollisionObjectType(ECC_Pawn);
    Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);Body->SetCollisionResponseToAllChannels(ECR_Block);Body->RegisterComponent();
    Boss->SetActorLocation(FVector(6000,0,200));
    auto* Contact=MakeRock(TEXT("Terrain"),FVector(6000,0,0));
    Advance(.5f);
    TestTrue(TEXT("보스 몸에 닿은 지형형도 파괴"),!IsValid(Contact)||Contact->IsActorBeingDestroyed());
    TestEqual(TEXT("보스 접촉 파편 한 번만 생성"),CountDebris(),1);
    Advance(3.f);
    TestEqual(TEXT("보스 접촉 파편도 정리"),CountDebris(),0);
    return true;
}
#endif
