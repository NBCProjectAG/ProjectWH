


#include "WHMonsterAIController.h"
#include "WH/Monster/Archer/WHArcherArcComponent.h"
#include "WH/Monster/Defense/WHDefenseTargetComponent.h"

#include "GameFramework/Pawn.h"
#include "WH/Characters/WHCharacter.h"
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
#include "Engine/OverlapResult.h"
#include "CollisionQueryParams.h"

namespace WHMonsterBB
{
	const FName TargetActor(TEXT("TargetActor"));
	const FName InvestigateLocation(TEXT("InvestigateLocation"));
	const FName HasInvestigateLocation(TEXT("HasInvestigateLocation"));
	const FName HomeLocation(TEXT("HomeLocation"));
	const FName ShouldReturnHome(TEXT("ShouldReturnHome"));
	const FName SupportActor(TEXT("SupportActor"));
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
	SharedObservedTarget.Reset();
	SharedObserver.Reset();
	NextSharedSightRefreshTime = 0.0;
	
	// 이전 교전의 지원 상태 초기화
	bSupportAlertHandled = false;
	SupportStartTime = -1.0;
	LastSupportLocation = FVector::ZeroVector;
	NextSupportRequestTime = 0.0;

	if (UBlackboardComponent* SupportBB = GetBlackboardComponent())
	{
		SupportBB->ClearValue(WHMonsterBB::SupportActor);
	}
	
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

	// 행동 트리 실행 전에 몬스터 BP의 시야와 청각 설정 반영
	ApplyMonsterPerceptionSettings(Monster);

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

void AWHMonsterAIController::ApplyMonsterPerceptionSettings(
    const AWHMonsterCharacterBase* Monster)
{
    if (!Monster || !MonsterPerception || !SightConfig || !HearingConfig) return;

    // 시야 유지 거리가 최초 감지 거리보다 작아지지 않도록 보정
    SightConfig->SightRadius = FMath::Max(0.f, Monster->GetMonsterSightRadius());
    SightConfig->LoseSightRadius = FMath::Max(
        SightConfig->SightRadius, Monster->GetMonsterLoseSightRadius());
    SightConfig->PeripheralVisionAngleDegrees = FMath::Clamp(
        Monster->GetMonsterSightHalfAngle(), 0.f, 180.f);
    SightConfig->SetMaxAge(FMath::Max(0.f, Monster->GetMonsterSightMaxAge()));
    HearingConfig->HearingRange = FMath::Max(0.f, Monster->GetMonsterHearingRange());
    HearingConfig->SetMaxAge(FMath::Max(0.f, Monster->GetMonsterHearingMaxAge()));

    // 이미 등록된 감각에도 새 값을 전달. 다른 몬스터를 제어하면 다시 적용
    MonsterPerception->ConfigureSense(*SightConfig);
    MonsterPerception->ConfigureSense(*HearingConfig);
    MonsterPerception->RequestStimuliListenerUpdate();
}

void AWHMonsterAIController::OnUnPossess()
{
    DefenseRetaliationTarget.Reset();
    DefenseRetaliationEndsAt=-1.;
	// 부모 함수 호출 전에 기존 몬스터 확인
	UE_LOG(LogTemp, Log, TEXT("[MonsterAI] UnPossessed: %s"),
		*GetNameSafe(GetPawn()));
	
	GetWorldTimerManager().ClearTimer(TargetRefreshTimerHandle);
	
	UnreachableTargets.Empty();
	SharedObservedTarget.Reset();
	SharedObserver.Reset();
	NextSharedSightRefreshTime = 0.0;
	
	// 이전 교전의 지원 상태 초기화
	bSupportAlertHandled = false;
	SupportStartTime = -1.0;
	LastSupportLocation = FVector::ZeroVector;
	NextSupportRequestTime = 0.0;

	if (UBlackboardComponent* SupportBB = GetBlackboardComponent())
	{
		SupportBB->ClearValue(WHMonsterBB::SupportActor);
	}
	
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

		AWHMonsterCharacterBase* SourceMonster =
			Cast<AWHMonsterCharacterBase>(Actor);

		if (!SourceMonster)
		{
			return;
		}
		
		// 지원 요청은 일반 소음과 별도로 처리
		if (Stimulus.Tag == FName(TEXT("MonsterAlert")))
		{
			UE_LOG(LogTemp, Log,
			TEXT("[MonsterSupport] %s heard alert from %s"),
			*GetNameSafe(GetPawn()),
			*GetNameSafe(SourceMonster));

			TryStartSupport(SourceMonster);
			return;
		}

		// 지원 중에는 다른 소음으로 조사 위치를 바꾸지 않음
		if (SupportStartTime >= 0.0)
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
		
		// 추적 또는 조사 중에는 반복되는 동료 소음으로 목적지를 덮어쓰지 않음
		if (const UBlackboardComponent* HearingBB =
			GetBlackboardComponent())
		{
			const AActor* CurrentTarget = Cast<AActor>(
				HearingBB->GetValueAsObject(WHMonsterBB::TargetActor));

			if (IsValid(CurrentTarget)
				|| HearingBB->GetValueAsBool(WHMonsterBB::HasInvestigateLocation))
			{
				return;
			}
		}

		// 전투 중인 동료가 알려 준 적 위치를 조사한다. 직접 발견 전에는
		// TargetActor를 지정하지 않아 벽 너머의 적을 곧바로 공격하지 않는다.
		LastHeardLocation = Stimulus.StimulusLocation;
		const AWHMonsterAIController* SourceAI =
			Cast<AWHMonsterAIController>(SourceMonster->GetController());
		AActor* ReportedTarget = SourceAI ? SourceAI->GetCombatTarget() : nullptr;
		if (!SourceMonster->IsDead() && IsValidCombatTarget(ReportedTarget))
		{
			LastHeardLocation = ReportedTarget->GetActorLocation();
		}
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
	
    // 등록된 방어물을 우선한다. 별도의 몬스터 컴포넌트는 필요 없다.
    auto* Objective=UWHDefenseTargetComponent::SelectTarget(Monster,Cast<AActor>(BB->GetValueAsObject(WHMonsterBB::TargetActor)));
    if (Objective && !ShouldSkipUnreachableTarget(Objective))
    {
        AActor* Target=DefenseRetaliationTarget.Get();
        if (GetWorld()->GetTimeSeconds()>=DefenseRetaliationEndsAt || !IsValidCombatTarget(Target) || ShouldSkipUnreachableTarget(Target)) Target=Objective;
        BB->SetValueAsBool(WHMonsterBB::ShouldReturnHome,false);
        BB->SetValueAsBool(WHMonsterBB::HasInvestigateLocation,false);
        BB->ClearValue(WHMonsterBB::InvestigateLocation);
        BB->ClearValue(WHMonsterBB::SupportActor);
        SupportStartTime=-1.; bHasHeardLocation=false; LastHeardLocation=FVector::ZeroVector;
        LastKnownTarget=Target; LastKnownTargetLocation=Target->GetActorLocation(); bHasLastKnownTargetLocation=true;
        BB->SetValueAsObject(WHMonsterBB::TargetActor,Target);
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
	
    auto* Archer=Monster->FindComponentByClass<UWHArcherArcComponent>();
    AActor* SharedTarget=Archer ? Archer->FindSharedSightTarget() : nullptr;

	// 가까이에서 유지 중인 타깃 위치 기록
	if (CanKeepCloseTarget(CurrentTarget) && !ShouldSkipUnreachableTarget(CurrentTarget))
	{
		LastKnownTarget = CurrentTarget;
		LastKnownTargetLocation = Archer ? Archer->GetShotAimLocation(CurrentTarget) : CurrentTarget->GetActorLocation();
		bHasLastKnownTargetLocation = true;
		
		// 재발견했으면 이전 복귀 요청도 취소한다.
		BB->SetValueAsBool(WHMonsterBB::ShouldReturnHome, false);
		// 플레이어 추적이 우선이므로 이전 조사 요청 정리
		bHasHeardLocation = false;
		LastHeardLocation = FVector::ZeroVector;

		BB->SetValueAsBool(
			WHMonsterBB::HasInvestigateLocation, false);

		BB->ClearValue(WHMonsterBB::InvestigateLocation);
		
		// 직접 추격을 우선하고 필요한 경우 지원 요청
		UpdateSupport();
		BroadcastSupportRequest();

		return;
	}

	APawn* SelectedTarget = nullptr;
	double ClosestDistanceSquared = TNumericLimits<double>::Max();

	for (AActor* Actor : VisibleActors)
	{
		APawn* PlayerPawn = Cast<APawn>(Actor);

		if (!IsValidCombatTarget(PlayerPawn))
		{
			continue;
		}
		
		// 감지 이벤트가 갱신되기 전의 오래된 목록으로 멀어진 적의 현재 위치를 읽지 않는다.
		const float SightLimit = FMath::Max(Monster->GetMonsterSightRadius(), Monster->GetMonsterLoseSightRadius());
		if (FVector::DistSquared(Monster->GetActorLocation(), PlayerPawn->GetActorLocation()) > FMath::Square(SightLimit)
			|| !LineOfSightTo(PlayerPawn)) continue;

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

    const bool bFromShared = !SelectedTarget && IsValidCombatTarget(SharedTarget) && !ShouldSkipUnreachableTarget(SharedTarget);
    if (bFromShared) SelectedTarget=Cast<APawn>(SharedTarget);
	if (SelectedTarget)
	{
        if (!bFromShared) if (auto* Arc=Monster->FindComponentByClass<UWHArcherArcComponent>()) Arc->RememberVisibleTarget(SelectedTarget);
		// 보이는 타깃의 마지막 위치 기록
		LastKnownTarget = SelectedTarget;
		LastKnownTargetLocation = Archer ? Archer->GetShotAimLocation(SelectedTarget) : SelectedTarget->GetActorLocation();
		bHasLastKnownTargetLocation = true;
		
		// 재발견했으면 이전 복귀 요청도 취소한다.
		BB->SetValueAsBool(WHMonsterBB::ShouldReturnHome, false);
		// 플레이어 추적이 우선이므로 이전 조사 요청 정리
		bHasHeardLocation = false;
		LastHeardLocation = FVector::ZeroVector;

		BB->SetValueAsBool(
			WHMonsterBB::HasInvestigateLocation, false);

		BB->ClearValue(WHMonsterBB::InvestigateLocation);

		BB->SetValueAsObject(
			WHMonsterBB::TargetActor, SelectedTarget);
	}
	else
	{
		FVector SharedLocation;
		if (AActor* Observed = FindSharedObservedTarget(SharedLocation))
		{
			// 동료가 보는 위치로 합류하되, 벽 너머 대상을 바로 공격하지 않는다.
			// 기존 지원 이동 대신 적 위치를 따라가므로 동료 뒤에서 뭉치지 않는다.
			SupportStartTime = -1.0;
			BB->ClearValue(WHMonsterBB::SupportActor);
			BB->SetValueAsBool(WHMonsterBB::ShouldReturnHome, false);
			BB->SetValueAsVector(WHMonsterBB::InvestigateLocation, SharedLocation);
			BB->SetValueAsBool(WHMonsterBB::HasInvestigateLocation, true);
			BB->ClearValue(WHMonsterBB::TargetActor);
			LastKnownTarget.Reset();
			bHasLastKnownTargetLocation = false;
			return;
		}
		if (IsValid(CurrentTarget)
			&& !IsValidCombatTarget(CurrentTarget))
		{
			// 사망 등으로 전투 대상에서 제외되면 복귀
			bSupportAlertHandled = false;
			bHasHeardLocation = false;
			LastHeardLocation = FVector::ZeroVector;

			SupportStartTime = -1.0;
			BB->ClearValue(WHMonsterBB::SupportActor);

			BB->SetValueAsBool(
				WHMonsterBB::HasInvestigateLocation, false);
			BB->ClearValue(WHMonsterBB::InvestigateLocation);

			const FVector HomeLocation =
				BB->GetValueAsVector(WHMonsterBB::HomeLocation);

			BB->SetValueAsBool(
				WHMonsterBB::ShouldReturnHome,
				FAISystem::IsValidLocation(HomeLocation));

			UE_LOG(LogTemp, Log,
				TEXT("[MonsterAI] %s dropped invalid target: %s"),
				*GetNameSafe(GetPawn()),
				*GetNameSafe(CurrentTarget));
		}
		else if (IsValidCombatTarget(CurrentTarget)
			&& bHasLastKnownTargetLocation
			&& LastKnownTarget.Get() == CurrentTarget)
		{
			// 살아 있는 타깃을 놓쳤을 때만 마지막 위치 조사
			bSupportAlertHandled = false;

			BB->SetValueAsVector(
				WHMonsterBB::InvestigateLocation,
				LastKnownTargetLocation);

			BB->SetValueAsBool(
				WHMonsterBB::HasInvestigateLocation, true);

			UE_LOG(LogTemp, Log,
				TEXT("[MonsterAI] %s investigate last target location: %s"),
				*GetNameSafe(GetPawn()),
				*LastKnownTargetLocation.ToString());
		}

		// 이전 타깃 기억 정리
		LastKnownTarget.Reset();
		LastKnownTargetLocation = FVector::ZeroVector;
		bHasLastKnownTargetLocation = false;

		BB->ClearValue(WHMonsterBB::TargetActor);
	}
	
	// 타깃 선택 결과에 따라 지원 상태 갱신
	UpdateSupport();
	BroadcastSupportRequest();
	
}

void AWHMonsterAIController::FinishInvestigation()
{
	FVector SharedLocation;
	if (!IsValid(GetCombatTarget()) && FindSharedObservedTarget(SharedLocation))
	{
		// 조사 지점에 도착했어도 동료가 계속 보고 있으면 최신 위치를 따라간다.
		if (auto* BB = GetBlackboardComponent())
		{
			BB->SetValueAsBool(WHMonsterBB::ShouldReturnHome, false);
			BB->SetValueAsVector(WHMonsterBB::InvestigateLocation, SharedLocation);
			BB->SetValueAsBool(WHMonsterBB::HasInvestigateLocation, true);
		}
		return;
	}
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
		&& SupportStartTime < 0.0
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
		// 교전과 조사가 끝났으므로 다음 지원 요청 허용
		bSupportAlertHandled = false;
		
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
	
	// 접근 포기 후 복귀한 경우에도 다음 교전 준비
	if (!IsValid(GetCombatTarget()) && SupportStartTime < 0.0)
	{
		bSupportAlertHandled = false;
	}
	
}

bool AWHMonsterAIController::CanKeepCloseTarget(
	AActor* TargetActor) const
{
	const AWHMonsterCharacterBase* Monster =
		Cast<AWHMonsterCharacterBase>(GetPawn());

	const APawn* TargetPawn = Cast<APawn>(TargetActor);

	if (!IsValid(Monster) || Monster->IsDead()
	|| !IsValidCombatTarget(TargetPawn))
	{
		return false;
	}

    // 곡사 컴포넌트가 있는 궁수는 이미 발견한 상대에게 사격 경로가 있으면 유지.
    // 다른 몬스터의 시야·추적 규칙에는 영향을 주지 않는다.
    if (const auto* Arc=Monster->FindComponentByClass<UWHArcherArcComponent>(); Arc && Arc->CanKeepOccludedTarget(TargetActor)) return true;

	// 조종 중인 몬스터의 설정 사용
	// Once a goblin has acquired a player, it can follow visible turns out
	// to its configured loss radius. First acquisition still uses sight FOV.
	const float KeepDistance = IsSharedSightMember(Monster)
		? FMath::Max(Monster->GetCloseTargetKeepDistance(), Monster->GetMonsterLoseSightRadius())
		: Monster->GetCloseTargetKeepDistance();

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
	|| !IsValidCombatTarget(AttackerPawn))
	{
		return;
	}

	UBlackboardComponent* BB = GetBlackboardComponent();
	if (!BB)
	{
		return;
	}
	
    if (UWHDefenseTargetComponent::SelectTarget(Monster))
    {
        DefenseRetaliationTarget=Attacker;
        DefenseRetaliationEndsAt=GetWorld()->GetTimeSeconds()+FMath::Max(0.f,DefenseRetaliationDuration);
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
	
	// 직접 피격된 위치 조사를 동료 지원보다 우선
	SupportStartTime = -1.0;
	BB->ClearValue(WHMonsterBB::SupportActor);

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

AActor* AWHMonsterAIController::GetCombatTarget() const
{
	const AWHMonsterCharacterBase* Monster =
		Cast<AWHMonsterCharacterBase>(GetPawn());

	const UBlackboardComponent* BB = GetBlackboardComponent();

	if (!IsValid(Monster) || Monster->IsDead() || !BB)
	{
		return nullptr;
	}

	AActor* Target = Cast<AActor>(
		BB->GetValueAsObject(WHMonsterBB::TargetActor));

	return IsValidCombatTarget(Target) ? Target : nullptr;
}

void AWHMonsterAIController::BroadcastSupportRequest()
{
	if (!HasAuthority() || bSupportAlertHandled
		|| !IsValid(GetCombatTarget()))
	{
		return;
	}

	AWHMonsterCharacterBase* Monster =
		Cast<AWHMonsterCharacterBase>(GetPawn());

	UWorld* World = GetWorld();

	if (!IsValid(Monster) || Monster->IsDead() || !World)
	{
		return;
	}

	const double CurrentTime = World->GetTimeSeconds();

	// 놓침·재발견이 반복돼도 요청이 쏟아지지 않도록 제한
	if (CurrentTime < NextSupportRequestTime)
	{
		return;
	}

	bSupportAlertHandled = true;
	NextSupportRequestTime = CurrentTime + 3.0;

	Monster->ReportMonsterNoise(FName(TEXT("MonsterAlert")));

	UE_LOG(LogTemp, Log,
		TEXT("[MonsterAI] %s requested support"),
		*GetNameSafe(Monster));
}

bool AWHMonsterAIController::TryStartSupport(
	AWHMonsterCharacterBase* Ally)
{
	AWHMonsterCharacterBase* Monster =
		Cast<AWHMonsterCharacterBase>(GetPawn());

	UBlackboardComponent* BB = GetBlackboardComponent();
	UWorld* World = GetWorld();

	if (!HasAuthority() || !BB || !World
	|| !IsValid(Monster) || Monster->IsDead()
	|| !IsValid(Ally) || Ally->IsDead()
	|| Ally == Monster)
	{
		UE_LOG(LogTemp, Log,
			TEXT("[MonsterSupport] %s rejected %s: invalid support state"),
			*GetNameSafe(Monster),
			*GetNameSafe(Ally));

		return false;
	}

	// 직접 추격 중이면 기존 타깃 유지
	AActor* CurrentTarget = GetCombatTarget();

	if (IsValid(CurrentTarget))
	{
		UE_LOG(LogTemp, Log,
			TEXT("[MonsterSupport] %s rejected %s: already chasing %s"),
			*GetNameSafe(Monster),
			*GetNameSafe(Ally),
			*GetNameSafe(CurrentTarget));

		return false;
	}

	// 이미 지원 중이면 기존 동료 유지
	if (SupportStartTime >= 0.0)
	{
		UE_LOG(LogTemp, Log,
			TEXT("[MonsterSupport] %s rejected %s: already supporting %s"),
			*GetNameSafe(Monster),
			*GetNameSafe(Ally),
			*GetNameSafe(BB->GetValueAsObject(
				WHMonsterBB::SupportActor)));

		return false;
	}

	const AWHMonsterAIController* AllyAI =
		Cast<AWHMonsterAIController>(Ally->GetController());

	if (!AllyAI)
	{
		UE_LOG(LogTemp, Log,
			TEXT("[MonsterSupport] %s rejected %s: missing ally AI"),
			*GetNameSafe(Monster),
			*GetNameSafe(Ally));

		return false;
	}

	// 요청한 동료가 아직 추격 중인지 확인
	if (!IsValid(AllyAI->GetCombatTarget()))
	{
		UE_LOG(LogTemp, Log,
			TEXT("[MonsterSupport] %s rejected %s: ally has no target"),
			*GetNameSafe(Monster),
			*GetNameSafe(Ally));

		return false;
	}

	LastSupportLocation = AllyAI->GetCombatTarget()->GetActorLocation();
	SupportStartTime = World->GetTimeSeconds();

	// 지원받아 합류한 몬스터는 요청을 재전파하지 않음
	bSupportAlertHandled = true;

	bHasHeardLocation = false;
	LastHeardLocation = FVector::ZeroVector;

	// 지원 대상을 먼저 지정해서 지원 행동으로 전환
	BB->SetValueAsObject(WHMonsterBB::SupportActor, Ally);

	BB->SetValueAsBool(
		WHMonsterBB::HasInvestigateLocation, false);
	BB->ClearValue(WHMonsterBB::InvestigateLocation);

	BB->SetValueAsBool(
		WHMonsterBB::ShouldReturnHome, false);

	UE_LOG(LogTemp, Log,
		TEXT("[MonsterAI] %s supports %s"),
		*GetNameSafe(Monster),
		*GetNameSafe(Ally));

	return true;
}

void AWHMonsterAIController::UpdateSupport()
{
	if (!HasAuthority() || SupportStartTime < 0.0)
	{
		return;
	}

	UBlackboardComponent* BB = GetBlackboardComponent();
	if (!BB)
	{
		return;
	}

	const AWHMonsterCharacterBase* Monster =
		Cast<AWHMonsterCharacterBase>(GetPawn());

	if (!IsValid(Monster) || Monster->IsDead())
	{
		SupportStartTime = -1.0;
		BB->ClearValue(WHMonsterBB::SupportActor);
		return;
	}

	// 직접 발견한 플레이어 추격이 우선
	if (IsValid(GetCombatTarget()))
	{
		SupportStartTime = -1.0;
		BB->ClearValue(WHMonsterBB::SupportActor);
		return;
	}

	AWHMonsterCharacterBase* Ally =
		Cast<AWHMonsterCharacterBase>(
			BB->GetValueAsObject(WHMonsterBB::SupportActor));

	// 동료가 죽거나 사라지면 기억한 위치 조사
	if (!IsValid(Ally) || Ally->IsDead())
	{
		FinishSupport();
		return;
	}

	// 동료가 너무 멀어지면 지원 종료
	const float MaxSupportDistance = HearingConfig
		? FMath::Max(0.f, HearingConfig->HearingRange)
		: 1500.f;

	if (FVector::DistSquared(
			Monster->GetActorLocation(), Ally->GetActorLocation())
		> FMath::Square(MaxSupportDistance))
	{
		FinishSupport();
		return;
	}

	const AWHMonsterAIController* AllyAI =
		Cast<AWHMonsterAIController>(Ally->GetController());
	AActor* AllyTarget = AllyAI ? AllyAI->GetCombatTarget() : nullptr;

	// 동료도 플레이어를 놓쳤다면 지원 종료
	if (!IsValidCombatTarget(AllyTarget))
	{
		FinishSupport();
		return;
	}

	LastSupportLocation = AllyTarget->GetActorLocation();

	// 제자리에서 사격하는 동료 곁에 계속 머무르지 않도록 합류 후
	// 적의 마지막 전달 위치를 조사한다. 이동이 막혀도 지원을 무한 유지하지 않는다.
	const bool bReachedAlly = FVector::DistSquared(
		Monster->GetActorLocation(), Ally->GetActorLocation()) <= FMath::Square(300.f);
	const bool bSupportTimedOut = GetWorld()
		&& GetWorld()->GetTimeSeconds() - SupportStartTime >= 8.0;
	if (bReachedAlly || bSupportTimedOut)
	{
		FinishSupport();
	}
}

void AWHMonsterAIController::FinishSupport()
{
	if (!HasAuthority() || SupportStartTime < 0.0)
	{
		return;
	}

	SupportStartTime = -1.0;

	UBlackboardComponent* BB = GetBlackboardComponent();
	if (!BB)
	{
		return;
	}

	const AWHMonsterCharacterBase* Monster =
		Cast<AWHMonsterCharacterBase>(GetPawn());

	// 직접 추적할 타깃이 없을 때만 조사로 전환
	if (IsValid(Monster) && !Monster->IsDead()
		&& !IsValid(GetCombatTarget()))
	{
		bSupportAlertHandled = false;
		
		BB->SetValueAsVector(
			WHMonsterBB::InvestigateLocation,
			LastSupportLocation);

		BB->SetValueAsBool(
			WHMonsterBB::HasInvestigateLocation, true);

		BB->SetValueAsBool(
			WHMonsterBB::ShouldReturnHome, false);
	}

	// 다음 행동을 준비한 뒤 지원 해제
	BB->ClearValue(WHMonsterBB::SupportActor);
}

bool AWHMonsterAIController::IsValidCombatTarget(
	const AActor* TargetActor) const
{
    if (const auto* Target=UWHDefenseTargetComponent::Find(TargetActor))
    {
        return Target->IsAvailable();
    }
	const AWHCharacter* Player =
		Cast<AWHCharacter>(TargetActor);

	// 살아 있고 플레이어가 조종하는 캐릭터만 허용
	return IsValid(Player)
		&& Player->IsPlayerControlled()
		&& !Player->IsDead();
}

bool AWHMonsterAIController::IsSharedSightMember(const AWHMonsterCharacterBase* Monster)
{
    if (!Monster || Monster->IsDead()) return false;
    for (const UClass* Class = Monster->GetClass(); Class; Class = Class->GetSuperClass())
    {
        const FName Name = Class->GetFName();
        if (Name == TEXT("BP_WHGoblin_C") || Name == TEXT("BP_WHGoblin_Shaman_C")) return true;
    }
    return false;
}

AActor* AWHMonsterAIController::FindSharedObservedTarget(FVector& OutLocation)
{
    const auto* Monster = Cast<AWHMonsterCharacterBase>(GetPawn());
    UWorld* World = GetWorld();
    if (!HasAuthority() || !World || !IsSharedSightMember(Monster)) return nullptr;
    // 기존 몬스터 BP의 청각 범위를 동료 정보가 전달되는 범위로 사용한다.
    const float Radius = FMath::Max(0.f, Monster->GetMonsterHearingRange());
    const double Now = World->GetTimeSeconds();
    if (Now >= NextSharedSightRefreshTime)
    {
        NextSharedSightRefreshTime = Now + .25;
        SharedObservedTarget.Reset();
        SharedObserver.Reset();
        TArray<FOverlapResult> Nearby;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(GoblinSharedSight), false, Monster);
        World->OverlapMultiByObjectType(Nearby, Monster->GetActorLocation(), FQuat::Identity,
            FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(Radius), Params);
        TSet<AActor*> Checked;
        double BestDistance = TNumericLimits<double>::Max();
        for (const FOverlapResult& Hit : Nearby)
        {
            auto* Ally = Cast<AWHMonsterCharacterBase>(Hit.GetActor());
            if (!Ally || Checked.Contains(Ally) || !IsSharedSightMember(Ally)) continue;
            Checked.Add(Ally);
            if (FVector::DistSquared(Monster->GetActorLocation(), Ally->GetActorLocation()) > FMath::Square(Radius)) continue;
            auto* AI = Cast<AWHMonsterAIController>(Ally->GetController());
            if (!AI || !AI->MonsterPerception) continue;
            TArray<AActor*> Seen;
            // Blackboard 타깃을 공유하면 공유받은 정보가 서로 순환한다.
            // 반드시 현재 직접 감지 중이며 실제 시선이 닿는 대상만 사용한다.
            AI->MonsterPerception->GetCurrentlyPerceivedActors(UAISense_Sight::StaticClass(), Seen);
            for (AActor* Candidate : Seen)
            {
                if (!IsValidCombatTarget(Candidate) || ShouldSkipUnreachableTarget(Candidate) || !AI->LineOfSightTo(Candidate)) continue;
                const float SightLimit = FMath::Max(Ally->GetMonsterSightRadius(), Ally->GetMonsterLoseSightRadius());
                if (FVector::DistSquared(Ally->GetActorLocation(), Candidate->GetActorLocation()) > FMath::Square(SightLimit)) continue;
                const double Distance = FVector::DistSquared(Monster->GetActorLocation(), Candidate->GetActorLocation());
                if (Distance >= BestDistance) continue;
                BestDistance = Distance;
                SharedObservedTarget = Candidate;
                SharedObserver = Ally;
                SharedObservedLocation = Candidate->GetActorLocation();
            }
        }
    }
    if (!IsValidCombatTarget(SharedObservedTarget.Get()) || ShouldSkipUnreachableTarget(SharedObservedTarget.Get()) || !IsSharedSightMember(SharedObserver.Get())
        || FVector::DistSquared(Monster->GetActorLocation(), SharedObserver->GetActorLocation()) > FMath::Square(Radius)) return nullptr;
    OutLocation = SharedObservedLocation;
    return SharedObservedTarget.Get();
}
