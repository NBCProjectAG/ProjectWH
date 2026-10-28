#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "WHArcherArcComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHArcherArcBallisticsTest,"ProjectWH.Monster.Archer.ArcBallistics",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FWHArcherArcBallisticsTest::RunTest(const FString&)
{
    // 평지·위층·아래층에서 계산된 화살이 목표 높이에 도달하는지 확인.
    const FVector Start(0,0,130);
    for (const FVector End:{FVector(800,0,80),FVector(1200,0,450),FVector(800,400,-200)})
    {
        FVector V;const bool Valid=UWHArcherArcComponent::SolveVelocity(Start,End,-980.f,45.f,3000.f,V);
        TestTrue(TEXT("높이 차이가 있는 목표의 발사 속도 계산"),Valid);
        if (!Valid) continue;
        const double T=FVector::Dist2D(Start,End)/V.Size2D();
        const FVector Land=Start+V*T+FVector(0,0,-490.*T*T);
        TestTrue(TEXT("포물선 끝점이 목표와 일치"),Land.Equals(End,.01));
        TestTrue(TEXT("발사 각도 45도"),FMath::IsNearlyEqual(V.Rotation().Pitch,45.,.01));
    }
    FVector V;
    TestFalse(TEXT("45도보다 가파른 목표는 잘못된 속도로 발사하지 않음"),UWHArcherArcComponent::SolveVelocity(Start,FVector(100,0,400),-980.f,45.f,3000.f,V));
    TestTrue(TEXT("더 높은 각도로 위층 목표 계산"),UWHArcherArcComponent::SolveVelocity(Start,FVector(400,0,600),-980.f,65.f,3000.f,V));
    TestFalse(TEXT("속도 상한을 넘는 목표는 거절"),UWHArcherArcComponent::SolveVelocity(Start,FVector(5000,0,130),-980.f,45.f,1000.f,V));
    TestFalse(TEXT("수평 거리가 없는 목표는 거절"),UWHArcherArcComponent::SolveVelocity(Start,Start,-980.f,45.f,3000.f,V));
    TestFalse(TEXT("중력 없는 화살은 곡사로 계산하지 않음"),UWHArcherArcComponent::SolveVelocity(Start,FVector(800,0,130),0.f,45.f,3000.f,V));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHArcherArcObstacleTest,"ProjectWH.Monster.Archer.ArcObstacles",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FWHArcherArcObstacleTest::RunTest(const FString&)
{
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false);ON_SCOPE_EXIT { W->DestroyWorld(false); };
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    UClass* Class=LoadClass<AActor>(nullptr,TEXT("/Game/WH/Monster/BP/BP_Monster/BP_WHGoblin_Archer.BP_WHGoblin_Archer_C"));
    if (!TestNotNull(TEXT("궁수 BP"),Class)) return false;
    auto* Archer=W->SpawnActor<AActor>(Class,FVector(0,0,70),FRotator::ZeroRotator,P);
    auto* Arc=Archer->FindComponentByClass<UWHArcherArcComponent>();if (!TestNotNull(TEXT("곡사 컴포넌트 연결"),Arc)) return false;
    USceneComponent* Spawn=nullptr;TInlineComponentArray<USceneComponent*> Components(Archer);
    for (auto* C:Components) if (C->GetFName()==TEXT("ArrowSpawnPoint")) Spawn=C;
    if (!TestNotNull(TEXT("화살 발사 위치"),Spawn)) return false;
    auto* Target=W->SpawnActor<AActor>(P);auto* Root=NewObject<USceneComponent>(Target);Target->SetRootComponent(Root);Root->RegisterComponent();
    const FVector Start=Spawn->GetComponentLocation();Target->SetActorLocation(Start+FVector(800,0,0));
    TestEqual(TEXT("장애물이 없으면 직사"),Arc->ChooseShot(Target),1);
    auto* Wall=W->SpawnActor<AActor>(P);auto* Box=NewObject<UBoxComponent>(Wall);Wall->SetRootComponent(Box);
    Box->SetBoxExtent(FVector(20,300,70));Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);Box->SetCollisionResponseToAllChannels(ECR_Block);Box->RegisterComponent();Wall->SetActorLocation(Start+FVector(400,0,0));
    TestEqual(TEXT("낮은 벽은 곡사 선택"),Arc->ChooseShot(Target),2);
    TestFalse(TEXT("발견한 적 없는 벽 뒤 상대는 유지하지 않음"),Arc->CanKeepOccludedTarget(Target));
    Arc->RememberVisibleTarget(Target);
    // 기억 시간이 지난 상태를 만들어도 유효한 곡사 경로가 있으면 타깃을 유지해야 한다.
    Arc->SightMemorySeconds=-1.f;
    TestTrue(TEXT("기억 시간 이후에도 낮은 벽 너머 곡사 대상 유지"),Arc->CanKeepOccludedTarget(Target));
    TestTrue(TEXT("쿨타임과 별개인 곡사 경로 검사"),Arc->HasArcPath(Target));
    auto* Roof=W->SpawnActor<AActor>(P);auto* Ceiling=NewObject<UBoxComponent>(Roof);Roof->SetRootComponent(Ceiling);
    Ceiling->SetBoxExtent(FVector(800,300,10));Ceiling->SetCollisionEnabled(ECollisionEnabled::QueryOnly);Ceiling->SetCollisionResponseToAllChannels(ECR_Block);Ceiling->RegisterComponent();Roof->SetActorLocation(Start+FVector(400,0,110));
    TestEqual(TEXT("벽과 천장이 모두 막으면 발사 금지"),Arc->ChooseShot(Target),0);
    TestFalse(TEXT("기억 시간이 지나고 천장까지 막힌 상대는 놓음"),Arc->CanKeepOccludedTarget(Target));
    Wall->Destroy();Roof->Destroy();
    Target->SetActorLocation(Start+FVector(1000,0,350));TestEqual(TEXT("열린 위층 사선"),Arc->ChooseShot(Target),1);
    Target->SetActorLocation(Start+FVector(1000,0,-350));TestEqual(TEXT("열린 아래층 사선"),Arc->ChooseShot(Target),1);
    return true;
}
#endif
