


#include "WHMonsterAIController.h"

#include "GameFramework/Pawn.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISense_Sight.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISense_Hearing.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardComponent.h"

namespace WHMonsterBB
{
	const FName TargetActor(TEXT("TargetActor"));
	const FName InvestigateLocation(TEXT("InvestigateLocation"));
	const FName HasInvestigateLocation(TEXT("HasInvestigateLocation"));
}

AWHMonsterAIController::AWHMonsterAIController()
{
	// 이후 Perception 컴포넌트 생성
	
	// 감지 컴포넌트 생성 및 컨트롤러에 등록
	MonsterPerception =
		CreateDefaultSubobject<UAIPerceptionComponent>(
			TEXT("MonsterPerception"));

	SetPerceptionComponent(*MonsterPerception);

	// 시야 설정 생성
	SightConfig =
		CreateDefaultSubobject<UAISenseConfig_Sight>(
			TEXT("SightConfig"));

	// 최초 발견 거리와 발견 후 유지 거리
	SightConfig->SightRadius = 1500.f;
	SightConfig->LoseSightRadius = 1800.f;

	// 정면 기준 좌우 60도
	SightConfig->PeripheralVisionAngleDegrees = 60.f;

	// 감지 정보의 최대 기억 시간
	SightConfig->SetMaxAge(5.f);
	
	// 청각 설정 생성
	HearingConfig =
		CreateDefaultSubobject<UAISenseConfig_Hearing>(
			TEXT("HearingConfig"));

	// 테스트용 청각 범위: 15m
	HearingConfig->HearingRange = 1500.f;
	HearingConfig->SetMaxAge(5.f);

	// 팀 판정 연결 전에는 모두 감지
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	
	// 팀 판정 연결 전에는 모두 감지
	HearingConfig->DetectionByAffiliation.bDetectEnemies = true;
	HearingConfig->DetectionByAffiliation.bDetectFriendlies = true;
	HearingConfig->DetectionByAffiliation.bDetectNeutrals = true;

	MonsterPerception->ConfigureSense(*SightConfig);
	MonsterPerception->ConfigureSense(*HearingConfig);
	MonsterPerception->SetDominantSense(
		UAISense_Sight::StaticClass());

	// 발견·놓침 이벤트 연결
	MonsterPerception->OnTargetPerceptionUpdated.AddDynamic(
		this,
		&AWHMonsterAIController::HandleTargetPerceptionUpdated);
}

void AWHMonsterAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	UE_LOG(LogTemp, Log, TEXT("[MonsterAI] Possessed: %s"),
		*GetNameSafe(InPawn));

	// 살아 있는 몬스터만 AI 실행
	const AWHMonsterCharacterBase* Monster =
		Cast<AWHMonsterCharacterBase>(InPawn);

	if (!Monster || Monster->IsDead())
	{
		return;
	}

	// 블루프린트에서 BT 지정 필요
	if (!MonsterBehaviorTree || !MonsterBehaviorTree->BlackboardAsset)
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[MonsterAI] BehaviorTree or Blackboard is missing"));
		return;
	}

	// BT에 지정된 Blackboard도 함께 초기화
	const bool bStarted = RunBehaviorTree(MonsterBehaviorTree);
	
	if (bStarted)
	{
		// BT 시작 전에 들어온 감지 결과 반영
		RefreshVisibleTarget();

		if (UBlackboardComponent* BB = GetBlackboardComponent())
		{
			if (bHasHeardLocation)
			{
				BB->SetValueAsVector(
					WHMonsterBB::InvestigateLocation,
					LastHeardLocation);
			}

			BB->SetValueAsBool(
				WHMonsterBB::HasInvestigateLocation,
				bHasHeardLocation);
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[MonsterAI] BT started: %s"),
		bStarted ? TEXT("true") : TEXT("false"));
}

void AWHMonsterAIController::OnUnPossess()
{
	// 부모 함수 호출 전에 기존 몬스터 확인
	UE_LOG(LogTemp, Log, TEXT("[MonsterAI] UnPossessed: %s"),
		*GetNameSafe(GetPawn()));

	Super::OnUnPossess();
}

void AWHMonsterAIController::HandleTargetPerceptionUpdated(
	AActor* Actor, FAIStimulus Stimulus)
{
	const AWHMonsterCharacterBase* ControlledMonster =
		Cast<AWHMonsterCharacterBase>(GetPawn());

	// 죽었거나 제어 중인 몬스터가 없으면 무시
	if (!ControlledMonster || ControlledMonster->IsDead())
	{
		return;
	}

	if (!IsValid(Actor) || Actor == GetPawn())
	{
		return;
	}

	// 시각: 플레이어 발견·놓침
	if (Stimulus.Type == UAISense::GetSenseID<UAISense_Sight>())
	{
		const APawn* TargetPawn = Cast<APawn>(Actor);

		if (!TargetPawn || !TargetPawn->IsPlayerControlled())
		{
			return;
		}

		if (Stimulus.WasSuccessfullySensed())
		{
			UE_LOG(LogTemp, Log,
				TEXT("[MonsterAI] %s detected player: %s"),
				*GetNameSafe(GetPawn()),
				*GetNameSafe(Actor));
		}
		else
		{
			UE_LOG(LogTemp, Log,
				TEXT("[MonsterAI] %s lost player: %s"),
				*GetNameSafe(GetPawn()),
				*GetNameSafe(Actor));
		}
		
		// 발견·놓침 결과를 Blackboard에 반영
		RefreshVisibleTarget();

		return;
	}

	// 청각: 몬스터가 발생시킨 전투 소음 처리
	if (Stimulus.Type == UAISense::GetSenseID<UAISense_Hearing>())
	{
		if (!Stimulus.WasSuccessfullySensed())
		{
			return;
		}

		const AWHMonsterCharacterBase* SourceMonster =
			Cast<AWHMonsterCharacterBase>(Actor);

		if (!SourceMonster)
		{
			return;
		}

		// 허용한 소음 종류만 처리
		const bool bIsCombatNoise =
			Stimulus.Tag == FName(TEXT("MonsterHurt")) ||
			Stimulus.Tag == FName(TEXT("MonsterAttack")) ||
			Stimulus.Tag == FName(TEXT("MonsterDeath"));

		if (!bIsCombatNoise)
		{
			return;
		}

		// 소음 발생 위치 저장
		LastHeardLocation = Stimulus.StimulusLocation;
		bHasHeardLocation = true;
		
		// BT가 읽을 조사 위치 기록
		if (UBlackboardComponent* BB = GetBlackboardComponent())
		{
			BB->SetValueAsVector(
				WHMonsterBB::InvestigateLocation,
				LastHeardLocation);

			// 위치를 먼저 기록한 뒤 조사 가능 상태로 변경
			BB->SetValueAsBool(
				WHMonsterBB::HasInvestigateLocation,
				true);
		}

		UE_LOG(LogTemp, Log,
			TEXT("[MonsterAI] %s heard %s from %s at %s"),
			*GetNameSafe(GetPawn()),
			*Stimulus.Tag.ToString(),
			*GetNameSafe(Actor),
			*LastHeardLocation.ToString());
	}
}

void AWHMonsterAIController::RefreshVisibleTarget()
{
	UBlackboardComponent* BB = GetBlackboardComponent();

	const AWHMonsterCharacterBase* Monster =
		Cast<AWHMonsterCharacterBase>(GetPawn());

	if (!BB || !Monster || Monster->IsDead())
	{
		return;
	}

	// 현재 시야로 감지 중인 대상 목록
	TArray<AActor*> VisibleActors;
	MonsterPerception->GetCurrentlyPerceivedActors(
		UAISense_Sight::StaticClass(), VisibleActors);

	AActor* CurrentTarget =
		Cast<AActor>(BB->GetValueAsObject(WHMonsterBB::TargetActor));

	APawn* SelectedTarget = nullptr;
	double ClosestDistanceSquared = TNumericLimits<double>::Max();

	for (AActor* Actor : VisibleActors)
	{
		APawn* PlayerPawn = Cast<APawn>(Actor);

		if (!IsValid(PlayerPawn) || !PlayerPawn->IsPlayerControlled())
		{
			continue;
		}

		// 기존 타깃이 보이면 유지
		if (PlayerPawn == CurrentTarget)
		{
			SelectedTarget = PlayerPawn;
			break;
		}

		// 새 타깃은 가장 가까운 플레이어
		const double DistanceSquared = FVector::DistSquared(
			Monster->GetActorLocation(),
			PlayerPawn->GetActorLocation());

		if (DistanceSquared < ClosestDistanceSquared)
		{
			ClosestDistanceSquared = DistanceSquared;
			SelectedTarget = PlayerPawn;
		}
	}

	if (SelectedTarget)
	{
		BB->SetValueAsObject(
			WHMonsterBB::TargetActor, SelectedTarget);
	}
	else
	{
		// 보이는 플레이어가 없으면 타깃 해제
		BB->ClearValue(WHMonsterBB::TargetActor);
	}
}

void AWHMonsterAIController::FinishInvestigation()
{
	// 컨트롤러의 소음 기억 초기화
	bHasHeardLocation = false;
	LastHeardLocation = FVector::ZeroVector;

	if (UBlackboardComponent* BB = GetBlackboardComponent())
	{
		// BT의 조사 상태 초기화
		BB->SetValueAsBool(
			WHMonsterBB::HasInvestigateLocation, false);

		BB->ClearValue(WHMonsterBB::InvestigateLocation);
	}
}
