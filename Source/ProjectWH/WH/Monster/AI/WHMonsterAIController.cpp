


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
#include "Engine/World.h"
#include "TimerManager.h"
#include "AITypes.h"

namespace WHMonsterBB
{
	const FName TargetActor(TEXT("TargetActor"));
	const FName InvestigateLocation(TEXT("InvestigateLocation"));
	const FName HasInvestigateLocation(TEXT("HasInvestigateLocation"));
	const FName HomeLocation(TEXT("HomeLocation"));
	const FName ShouldReturnHome(TEXT("ShouldReturnHome"));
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
	
	// 이전 제어에서 사용한 타이머 정리
	GetWorldTimerManager().ClearTimer(TargetRefreshTimerHandle);
	
	UnreachableTargets.Empty();
	
	// 이전 타깃의 위치 기억 정리
	LastKnownTarget.Reset();
	LastKnownTargetLocation = FVector::ZeroVector;
	bHasLastKnownTargetLocation = false;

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
		if (UBlackboardComponent* BB = GetBlackboardComponent())
		{
			// 제어 시작 위치를 복귀 지점으로 저장
			BB->SetValueAsVector(
				WHMonsterBB::HomeLocation,
				Monster->GetActorLocation());

			BB->SetValueAsBool(
				WHMonsterBB::ShouldReturnHome, false);

			// 초기 감지 결과 반영
			RefreshVisibleTarget();
			if (bHasHeardLocation)
			{
				BB->SetValueAsVector(
					WHMonsterBB::InvestigateLocation,
					LastHeardLocation);
			}

			BB->SetValueAsBool(
				WHMonsterBB::HasInvestigateLocation,
				bHasHeardLocation);
			
			// 시야 밖에서 유지한 타깃도 계속 거리와 가림 확인
			GetWorldTimerManager().SetTimer(
				TargetRefreshTimerHandle,
				this,
				&AWHMonsterAIController::RefreshVisibleTarget,
				0.1f,
				true);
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
	
	GetWorldTimerManager().ClearTimer(TargetRefreshTimerHandle);
	
	UnreachableTargets.Empty();
	
	// 이전 타깃의 위치 기억 정리
	LastKnownTarget.Reset();
	LastKnownTargetLocation = FVector::ZeroVector;
	bHasLastKnownTargetLocation = false;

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
		// 사망하거나 제어 대상이 없으면 갱신 중단
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(
				TargetRefreshTimerHandle);
		}

		return;
	}
	
	// 사라진 액터의 실패 기록 정리
	for (auto It = UnreachableTargets.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}

	// 현재 시야로 감지 중인 대상 목록
	TArray<AActor*> VisibleActors;
	MonsterPerception->GetCurrentlyPerceivedActors(
		UAISense_Sight::StaticClass(), VisibleActors);

	AActor* CurrentTarget =
		Cast<AActor>(BB->GetValueAsObject(WHMonsterBB::TargetActor));
	
	// 가까이에서 유지 중인 타깃 위치 기록
	if (CanKeepCloseTarget(CurrentTarget) && !ShouldSkipUnreachableTarget(CurrentTarget))
	{
		LastKnownTarget = CurrentTarget;
		LastKnownTargetLocation = CurrentTarget->GetActorLocation();
		bHasLastKnownTargetLocation = true;

		return;
	}

	APawn* SelectedTarget = nullptr;
	double ClosestDistanceSquared = TNumericLimits<double>::Max();

	for (AActor* Actor : VisibleActors)
	{
		APawn* PlayerPawn = Cast<APawn>(Actor);

		if (!IsValid(PlayerPawn) || !PlayerPawn->IsPlayerControlled())
		{
			continue;
		}
		
		// 접근 실패 후 보류 중인 플레이어는 건너뜀
		if (ShouldSkipUnreachableTarget(PlayerPawn))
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
		// 보이는 타깃의 마지막 위치 기록
		LastKnownTarget = SelectedTarget;
		LastKnownTargetLocation = SelectedTarget->GetActorLocation();
		bHasLastKnownTargetLocation = true;

		BB->SetValueAsObject(
			WHMonsterBB::TargetActor, SelectedTarget);
	}
	else
	{
		// 놓친 타깃의 저장된 위치로 조사
		if (IsValid(CurrentTarget)
			&& bHasLastKnownTargetLocation
			&& LastKnownTarget.Get() == CurrentTarget)
		{
			BB->SetValueAsVector(
				WHMonsterBB::InvestigateLocation,
				LastKnownTargetLocation);

			BB->SetValueAsBool(
				WHMonsterBB::HasInvestigateLocation,
				true);

			UE_LOG(LogTemp, Log,
				TEXT("[MonsterAI] %s investigate last target location: %s"),
				*GetNameSafe(GetPawn()),
				*LastKnownTargetLocation.ToString());
		}

		// 같은 위치로 조사를 반복하지 않도록 기억 소모
		LastKnownTarget.Reset();
		LastKnownTargetLocation = FVector::ZeroVector;
		bHasLastKnownTargetLocation = false;

		// 조사 위치를 준비한 뒤 추격 종료
		BB->ClearValue(WHMonsterBB::TargetActor);
	}
}

void AWHMonsterAIController::FinishInvestigation()
{
	// 조사에 사용한 소음 기억 정리
	bHasHeardLocation = false;
	LastHeardLocation = FVector::ZeroVector;

	UBlackboardComponent* BB = GetBlackboardComponent();
	if (!BB)
	{
		return;
	}

	const AWHMonsterCharacterBase* Monster =
		Cast<AWHMonsterCharacterBase>(GetPawn());

	AActor* Target = Cast<AActor>(
		BB->GetValueAsObject(WHMonsterBB::TargetActor));

	const FVector HomeLocation =
		BB->GetValueAsVector(WHMonsterBB::HomeLocation);

	// 살아 있고 타깃이 없으면 복귀 요청
	const bool bShouldReturn =
		IsValid(Monster)
		&& !Monster->IsDead()
		&& !IsValid(Target)
		&& FAISystem::IsValidLocation(HomeLocation);

	BB->SetValueAsBool(
		WHMonsterBB::ShouldReturnHome,
		bShouldReturn);

	// 복귀 상태를 준비한 뒤 조사 종료
	BB->SetValueAsBool(
		WHMonsterBB::HasInvestigateLocation, false);

	BB->ClearValue(WHMonsterBB::InvestigateLocation);

	if (bShouldReturn)
	{
		UE_LOG(LogTemp, Log,
			TEXT("[MonsterAI] %s return home requested: %s"),
			*GetNameSafe(GetPawn()),
			*HomeLocation.ToString());
	}
}

void AWHMonsterAIController::FinishReturnHome()
{
	if (UBlackboardComponent* BB = GetBlackboardComponent())
	{
		// 복귀 요청 정리
		BB->SetValueAsBool(
			WHMonsterBB::ShouldReturnHome, false);
	}
}

bool AWHMonsterAIController::CanKeepCloseTarget(
	AActor* TargetActor) const
{
	const AWHMonsterCharacterBase* Monster =
		Cast<AWHMonsterCharacterBase>(GetPawn());

	const APawn* TargetPawn = Cast<APawn>(TargetActor);

	if (!IsValid(Monster) || Monster->IsDead()
		|| !IsValid(TargetPawn)
		|| !TargetPawn->IsPlayerControlled())
	{
		return false;
	}

	// 조종 중인 몬스터의 설정 사용
	const float KeepDistance =
		Monster->GetCloseTargetKeepDistance();

	if (KeepDistance <= 0.f)
	{
		return false;
	}

	const double DistanceSquared = FVector::DistSquared(
		Monster->GetActorLocation(),
		TargetPawn->GetActorLocation());

	if (DistanceSquared > FMath::Square(KeepDistance))
	{
		return false;
	}

	// 가까워도 벽에 가려지면 유지하지 않음
	return LineOfSightTo(TargetPawn);
}

void AWHMonsterAIController::EndPlay(
	const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(
			TargetRefreshTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void AWHMonsterAIController::NotifyAttackedBy(AActor* Attacker)
{
	if (!HasAuthority())
	{
		return;
	}

	const AWHMonsterCharacterBase* Monster =
		Cast<AWHMonsterCharacterBase>(GetPawn());

	APawn* AttackerPawn = Cast<APawn>(Attacker);

	// 살아 있는 몬스터가 플레이어에게 맞았을 때만 처리
	if (!IsValid(Monster) || Monster->IsDead()
		|| !IsValid(AttackerPawn)
		|| !AttackerPawn->IsPlayerControlled())
	{
		return;
	}

	UBlackboardComponent* BB = GetBlackboardComponent();
	if (!BB)
	{
		return;
	}
	
	// 다시 공격한 플레이어는 재평가
	UnreachableTargets.Remove(
		TWeakObjectPtr<AActor>(AttackerPawn));

	// 현재 감지 결과부터 반영
	RefreshVisibleTarget();

	AActor* CurrentTarget = Cast<AActor>(
		BB->GetValueAsObject(WHMonsterBB::TargetActor));

	// 추적 가능한 플레이어가 있으면 현재 추격 유지
	if (IsValid(CurrentTarget))
	{
		return;
	}

	// 보이지 않는 공격자의 위치는 피격 순간에만 기록
	const FVector AttackerLocation =
		AttackerPawn->GetActorLocation();

	BB->SetValueAsVector(
		WHMonsterBB::InvestigateLocation,
		AttackerLocation);

	BB->SetValueAsBool(
		WHMonsterBB::HasInvestigateLocation, true);

	// 복귀 중이었다면 조사를 우선
	BB->SetValueAsBool(
		WHMonsterBB::ShouldReturnHome, false);

	UE_LOG(LogTemp, Log,
		TEXT("[MonsterAI] %s investigate attacker: %s at %s"),
		*GetNameSafe(Monster),
		*GetNameSafe(AttackerPawn),
		*AttackerLocation.ToString());
}

void AWHMonsterAIController::AbandonUnreachableTarget(
    AActor* Target)
{
    UBlackboardComponent* BB = GetBlackboardComponent();
    UWorld* World = GetWorld();

    const AWHMonsterCharacterBase* Monster =
        Cast<AWHMonsterCharacterBase>(GetPawn());

    if (!HasAuthority() || !BB || !World
        || !IsValid(Monster) || Monster->IsDead()
        || !IsValid(Target))
    {
        return;
    }

    // 이미 다른 타깃으로 바뀌었다면 건드리지 않음
    if (BB->GetValueAsObject(WHMonsterBB::TargetActor) != Target)
    {
        return;
    }

    // 같은 위치의 타깃은 10초 뒤 재시도
    FWHUnreachableTargetMemory Memory;
    Memory.Location = Target->GetActorLocation();
    Memory.RetryTime = World->GetTimeSeconds() + 10.0;

    UnreachableTargets.Add(
        TWeakObjectPtr<AActor>(Target), Memory);

    StopMovement();
    ClearFocus(EAIFocusPriority::Gameplay);

    // 포기한 위치를 다시 조사하지 않도록 기억 정리
    LastKnownTarget.Reset();
    LastKnownTargetLocation = FVector::ZeroVector;
    bHasLastKnownTargetLocation = false;

    LastHeardLocation = FVector::ZeroVector;
    bHasHeardLocation = false;

    const FVector HomeLocation =
        BB->GetValueAsVector(WHMonsterBB::HomeLocation);

    // 복귀 상태를 준비한 뒤 추격 종료
    BB->SetValueAsBool(
        WHMonsterBB::ShouldReturnHome,
        FAISystem::IsValidLocation(HomeLocation));

    BB->SetValueAsBool(
        WHMonsterBB::HasInvestigateLocation, false);

    BB->ClearValue(WHMonsterBB::InvestigateLocation);
    BB->ClearValue(WHMonsterBB::TargetActor);

    UE_LOG(LogTemp, Log,
        TEXT("[MonsterAI] %s abandoned unreachable target: %s"),
        *GetNameSafe(Monster),
        *GetNameSafe(Target));
}

bool AWHMonsterAIController::ShouldSkipUnreachableTarget(
    AActor* Target)
{
    if (!IsValid(Target))
    {
        return true;
    }

    const TWeakObjectPtr<AActor> TargetKey(Target);

    const FWHUnreachableTargetMemory* Memory =
        UnreachableTargets.Find(TargetKey);

    if (!Memory)
    {
        return false;
    }

    const UWorld* World = GetWorld();
    if (!World)
    {
        return true;
    }

    // 위치가 100cm 이상 바뀌거나 재시도 시간이 되면 해제
    const bool bMoved =
        FVector::DistSquared(
            Target->GetActorLocation(), Memory->Location)
        >= FMath::Square(100.f);

    const bool bRetryTimeReached =
        World->GetTimeSeconds() >= Memory->RetryTime;

    if (bMoved || bRetryTimeReached)
    {
        UnreachableTargets.Remove(TargetKey);
        return false;
    }

    return true;
}
