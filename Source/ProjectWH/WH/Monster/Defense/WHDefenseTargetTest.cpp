#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "WHDefenseTargetComponent.h"
#include "WH/Monster/AI/WHMonsterAIController.h"
#include "Engine/World.h"
#include "Components/SceneComponent.h"
#include "Misc/ScopeExit.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWHDefenseTargetTest,"ProjectWH.Monster.Defense.Registration",
 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWHDefenseTargetTest::RunTest(const FString& Parameters)
{
 auto* W=UWorld::CreateWorld(EWorldType::Game,false);
 ON_SCOPE_EXIT { W->DestroyWorld(false); };
 auto Spawn=[W](float X) {
  auto* A=W->SpawnActor<AActor>();
  auto* Root=NewObject<USceneComponent>(A); A->SetRootComponent(Root);Root->RegisterComponent();
  A->SetActorLocation(FVector(X,0,0)); return A;
 };
 auto* M=Spawn(0);auto* A=Spawn(500);auto* B=Spawn(1000);
 auto Add=[](AActor* Owner) {
  auto* C=NewObject<UWHDefenseTargetComponent>(Owner);Owner->AddInstanceComponent(C);C->RegisterComponent();Owner->DispatchBeginPlay();return C;
 };
 auto* CA=Add(A);auto* CB=Add(B);
 TestTrue(TEXT("일반 Actor에도 태그 등록"),A->ActorHasTag(UWHDefenseTargetComponent::TargetTag));
 TestTrue(TEXT("체력과 ASC 없이 사용"),CA->IsAvailable());
 TestTrue(TEXT("가까운 대상 선택"),UWHDefenseTargetComponent::SelectTarget(M)==A);
 TestTrue(TEXT("기존 대상 유지"),UWHDefenseTargetComponent::SelectTarget(M,B)==B);
 CA->SetTargetEnabled(false);
 TestFalse(TEXT("비활성화 태그 제거"),A->ActorHasTag(UWHDefenseTargetComponent::TargetTag));
 TestTrue(TEXT("비활성 대상 제외"),UWHDefenseTargetComponent::SelectTarget(M)==B);
 CB->AggroRadius=999.f;
 TestNull(TEXT("반경 밖 제외"),UWHDefenseTargetComponent::SelectTarget(M));
 CB->AggroRadius=1000.f;
 TestTrue(TEXT("반경 경계 포함"),UWHDefenseTargetComponent::SelectTarget(M)==B);
 CA->SetTargetEnabled(true);CA->AggroRadius=0.f;
 TestTrue(TEXT("재등록"),UWHDefenseTargetComponent::SelectTarget(M)==A);
 A->Destroy();B->Destroy();
 TestNull(TEXT("파괴 후 목록 정리"),UWHDefenseTargetComponent::SelectTarget(M));
 TestEqual(TEXT("반격 기본 시간"),GetDefault<AWHMonsterAIController>()->DefenseRetaliationDuration,5.f);
 return true;
}
#endif
