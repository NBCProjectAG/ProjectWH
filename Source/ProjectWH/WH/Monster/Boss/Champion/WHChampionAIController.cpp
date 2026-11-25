#include "WHChampionAIController.h"
#include "WHChampionCombatComponent.h"
#include "WH/Monster/Boss/Shared/WHChampionArena.h"
#include "Perception/AIPerceptionComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "WHBTTask_ChampionCombat.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardData.h"
#include "BehaviorTree/Composites/BTComposite_Sequence.h"
#include "WH/Monster/WHMonsterCharacterBase.h"

void AWHChampionAIController::OnPossess(APawn* InPawn)
{
	// 기존 BP의 부모를 바꾸지 않아도 컨트롤러 교체로 사용 가능
	if (auto* Monster = Cast<AWHMonsterCharacterBase>(InPawn))
	{
		// 블루프린트에 넣은 설정이 있으면 유지하고 없을 때만 기본값으로 생성
		if (!Monster->FindComponentByClass<UWHChampionCombatComponent>())
		{
			auto* Settings = NewObject<UWHChampionCombatComponent>(Monster);
			Monster->AddInstanceComponent(Settings);
			Settings->RegisterComponent();
		}
	}

	// 기존 공격 능력이 읽는 대상 키를 그대로 사용하고 대상 선택만 보스방 기준으로 변경
	MonsterBehaviorTree = NewObject<UBehaviorTree>(this);
	MonsterBehaviorTree->BlackboardAsset = LoadObject<UBlackboardData>(nullptr,
		TEXT("/Game/WH/Monster/AI/BB_WHMonster.BB_WHMonster"));
	// 전투 태스크 하나로 접근, 공격, 간보기를 반복
	auto* Root = NewObject<UBTComposite_Sequence>(MonsterBehaviorTree);
	auto* Combat = NewObject<UWHBTTask_ChampionCombat>(Root);
	FBTCompositeChild Child;
	Child.ChildTask = Combat;
	Root->Children.Add(Child);
	MonsterBehaviorTree->RootNode = Root;
    // 부모가 가진 감지 알림과 주기 갱신만 이 보스 인스턴스에서 해제
    if (MonsterPerception) MonsterPerception->OnTargetPerceptionUpdated.RemoveAll(this);
    Super::OnPossess(InPawn);
    GetWorldTimerManager().ClearTimer(TargetRefreshTimerHandle);
    ArenaTarget.Reset();
    bEntrancePlayed = false;
    RefreshArenaTarget();
    // 경직으로 행동 트리가 멈춰도 퇴장과 사망, 연출 종료는 계속 확인
    GetWorldTimerManager().SetTimer(ArenaRefreshTimer, FTimerDelegate::CreateWeakLambda(this,
        [this]() { RefreshArenaTarget(); }), .1f, true);
}

AActor* AWHChampionAIController::RefreshArenaTarget()
{
    if (!HasAuthority()) return nullptr;
    auto* Monster = Cast<AWHMonsterCharacterBase>(GetPawn());
    auto* Settings = Monster ? Monster->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
    auto* Arena = Settings ? Settings->CombatArena.Get() : nullptr;
    const auto Allowed = [&](AActor* Actor)
    {
        return Monster && !Monster->IsDead() && IsValid(Arena)
            && IsValidCombatTarget(Actor) && Arena->ContainsLocation(Actor->GetActorLocation());
    };
    if (!Allowed(ArenaTarget.Get()))
    {
        ArenaTarget.Reset();
        double Nearest = TNumericLimits<double>::Max();
        for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
        {
            APawn* Player = It->Get() ? It->Get()->GetPawn().Get() : nullptr;
            if (!Allowed(Player)) continue;
            const double Distance = FVector::DistSquared(Monster->GetActorLocation(), Player->GetActorLocation());
            if (Distance < Nearest) { Nearest = Distance; ArenaTarget = Player; }
        }
    }
    if (Settings)
    {
        if (ArenaTarget.IsValid() && !bEntrancePlayed)
        {
            bEntrancePlayed = true;
            StopMovement();
            Monster->GetCharacterMovement()->StopMovementImmediately();
            SetFocus(ArenaTarget.Get());
            Settings->BeginEntrance();
        }
        else if (!ArenaTarget.IsValid())
        {
            // 돌진에 끌려 경계를 잠깐 넘어가도 입장 연출을 다시 허용하지 않는다.
            // 대상 추적은 다시 시작할 수 있지만 입장 연출은 이 보스 제어 중 한 번만 재생한다.
            Settings->EndEntrance();
        }
        Settings->UpdateEntrance();
    }
    // 외부 피격 알림이 적어 둔 대상도 방 판정 결과로 다시 맞춤
    if (auto* BB = GetBlackboardComponent())
    {
        BB->SetValueAsObject(TEXT("TargetActor"), ArenaTarget.Get());
        BB->ClearValue(TEXT("SupportActor"));
        BB->SetValueAsBool(TEXT("HasInvestigateLocation"), false);
    }
    return ArenaTarget.Get();
}

void AWHChampionAIController::OnUnPossess()
{
    GetWorldTimerManager().ClearTimer(ArenaRefreshTimer);
    if (APawn* ControlledPawn = GetPawn())
        if (auto* Settings = ControlledPawn->FindComponentByClass<UWHChampionCombatComponent>()) Settings->EndEntrance();
    ArenaTarget.Reset();
    bEntrancePlayed = false;
    Super::OnUnPossess();
}

void AWHChampionAIController::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(ArenaRefreshTimer);
    Super::EndPlay(Reason);
}
