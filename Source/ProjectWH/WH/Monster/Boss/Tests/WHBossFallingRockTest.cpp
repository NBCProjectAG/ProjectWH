#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WH/Monster/Boss/Shared/WHBossFallingRock.h"
#include "WH/Monster/Boss/Champion/WHChampionCombatComponent.h"
#include "WH/PCG/WHRoomComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "GeometryCollection/GeometryCollectionObject.h"
#include "GeometryCollectionProxyData.h"
#include "GeometryCollection/GeometryCollection.h"
#include "PhysicsProxy/GeometryCollectionPhysicsProxy.h"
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
    World->bShouldSimulatePhysics=true;
    World->BeginPlay();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Owner=World->SpawnActor<AActor>(Spawn);
    auto* Room=NewObject<UWHRoomComponent>(Owner);Owner->AddInstanceComponent(Room);Room->RegisterComponent();
    Room->InitRoom({});Room->ConfigureManualClearRule();Owner->DispatchBeginPlay();Room->StartRoom();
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
    // 모든 메시 변형의 실제 조각에 물리 충돌 형상이 들어 있는지도 검사한다.
    for (const auto* Rock : {Impact,Terrain})
        for (const auto& Pair : Rock->FracturedMeshes)
        {
            if (!TestNotNull(TEXT("파쇄 에셋"),Pair.Value.Get())) continue;
            const auto Collection=Pair.Value->GetGeometryCollection();
            const auto* Hulls=Collection->FindAttribute<TSet<int32>>(TEXT("TransformToConvexIndices"),FGeometryCollection::TransformGroup);
            TestNotNull(TEXT("조각별 충돌 형상 연결"),Hulls);
            for(int32 I=0;Hulls && I<Collection->SimulationType.Num();++I)
                if(Collection->SimulationType[I]==FGeometryCollection::ESimulationTypes::FST_Rigid)
                    TestTrue(FString::Printf(TEXT("%s 조각 %d 충돌 형상"),*Pair.Value->GetName(),I),(*Hulls)[I].Num()>0);
        }
    Advance(.5f);
    TestTrue(TEXT("착지형은 착지 후 제거"),!IsValid(Impact)||Impact->IsActorBeingDestroyed());
    TestEqual(TEXT("지형형은 착지 후 남음"),Terrain->GetRockState(),EWHRockfallStateType::Solid);
    TestFalse(TEXT("일반 공격에는 유지"),Terrain->NotifyAttackHit(Other,FVector::ZeroVector,FVector::ForwardVector));
    TestTrue(TEXT("보스 공격에는 파괴"),Terrain->NotifyAttackHit(Boss,FVector::ZeroVector,FVector::ForwardVector));
    TestFalse(TEXT("한 번 깨진 낙석 중복 파괴 방지"),Terrain->NotifyAttackHit(Boss,FVector::ZeroVector,FVector::ForwardVector));
    TestEqual(TEXT("두 낙석의 Chaos 파편 생성"),CountDebris(),2);
    // 액터만 생성되고 조각이 제자리에 멈추는 오류도 검사한다.
    UGeometryCollectionComponent* MovingPieces=nullptr;
    for(TActorIterator<AActor> It(World);It;++It)
        if(auto* C=It->FindComponentByClass<UGeometryCollectionComponent>()) { MovingPieces=C;break; }
    TArray<FVector3f> Before;
    if(MovingPieces && MovingPieces->GetDynamicCollection())
        for(int32 I=0;I<MovingPieces->GetDynamicCollection()->GetNumTransforms();++I)
            Before.Add(MovingPieces->GetDynamicCollection()->GetTransform(I).GetTranslation());
    Advance(.5f);
    TestTrue(TEXT("Chaos 물리 프록시 생성"),MovingPieces && MovingPieces->GetPhysicsProxy()!=nullptr);
    // NullRHI에서는 화면 Bounds 갱신이 생략되므로 실제 조각의 물리 좌표를 비교한다.
    // 통째로 떨어지는 루트만 이동한 경우는 성공으로 보지 않는다.
    int32 MovedPieces=0;
    if(MovingPieces && MovingPieces->GetDynamicCollection())
    {
        const auto* D=MovingPieces->GetDynamicCollection();
        const auto Rest=MovingPieces->GetRestCollection()->GetGeometryCollection();
        for(int32 I=0;I<D->GetNumTransforms() && I<Before.Num();++I)
            if(Rest->SimulationType[I]==FGeometryCollection::ESimulationTypes::FST_Rigid && D->Active[I]
                && FVector3f::Dist(Before[I],D->GetTransform(I).GetTranslation())>1.f) ++MovedPieces;
    }
    AddInfo(FString::Printf(TEXT("실제로 이동한 개별 파편: %d"),MovedPieces));
    TestTrue(TEXT("둘 이상의 개별 파편이 실제 이동"),MovedPieces>=2);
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
    for (const TCHAR* IncomingType : {TEXT("Terrain"), TEXT("DamageOnly")})
    {
        auto* Old=MakeRock(TEXT("Terrain"),FVector(9000,0,0));
        Advance(.5f);
        auto* Incoming=MakeRock(IncomingType,FVector(9000,0,0));
        FindFProperty<FFloatProperty>(Incoming->GetClass(),TEXT("FallDuration"))->SetPropertyValue_InContainer(Incoming,1.f);
        Advance(.15f);
        TestTrue(TEXT("새 바위 경고 및 낙하 초반에는 기존 바위 유지"),IsValid(Old) && !Old->IsActorBeingDestroyed());
        Advance(1.1f);
        TestTrue(TEXT("새 낙석 접촉으로 기존 바위 파쇄"),!IsValid(Old)||Old->IsActorBeingDestroyed());
        const bool bTerrain=FString(IncomingType)==TEXT("Terrain");
        if (bTerrain) TestTrue(TEXT("새 지형형 바위는 착지 후 유지"),IsValid(Incoming) && Incoming->GetRockState()==EWHRockfallStateType::Solid);
        else TestTrue(TEXT("새 착지 파괴형도 파쇄"),!IsValid(Incoming)||Incoming->IsActorBeingDestroyed());
        TestEqual(TEXT("접촉 파편이 중복 없이 생성"),CountDebris(),bTerrain?1:2);
        if (IsValid(Incoming)) Incoming->Destroy();
        Advance(3.f);
    }
    return true;
}
#endif
