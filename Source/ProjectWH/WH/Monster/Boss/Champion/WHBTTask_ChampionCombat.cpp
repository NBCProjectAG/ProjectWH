#include "WHBTTask_ChampionCombat.h"
#include "WH/Monster/Boss/Champion/Skills/WHChampionBackstepAbility.h"
#include "WHChampionPatternDistance.h"
#include "Components/SkeletalMeshComponent.h"
#include "WH/Monster/Boss/Shared/WHChampionPushComponent.h"
#include "Animation/AnimMontage.h"
#include "WHChampionCombatComponent.h"
#include "WH/Monster/Boss/Champion/Skills/WHChampionChargeAbility.h"
#include "WH/Monster/Boss/Champion/Skills/WHChampionTripleStompAbility.h"
#include "WH/Monster/Boss/Champion/Skills/WHChampionMeleeAbility.h"
#include "WHChampionAIController.h"
#include "AbilitySystemComponent.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"
#include "Engine/World.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Monster/AI/WHMonsterAIController.h"
#include "WH/Monster/Ability/WHMonsterMeleeAbility.h"

UWHBTTask_ChampionCombat::UWHBTTask_ChampionCombat()
{
	NodeName = TEXT("Champion Combat");
	// 여러 마리가 같은 트리를 써도 공격 상태는 각자 관리
	bCreateNodeInstance = true;
	bNotifyTick = true;
	bNotifyTaskFinished = true;
}

EBTNodeResult::Type UWHBTTask_ChampionCombat::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	Cleanup();
	ControlledAI = OwnerComp.GetAIOwner();
	const auto* Monster = ControlledAI.IsValid()
		? Cast<AWHMonsterCharacterBase>(ControlledAI->GetPawn()) : nullptr;
	if (!Monster || !Monster->HasAuthority() || Monster->IsDead()
		|| !Monster->FindComponentByClass<UWHChampionCombatComponent>()) return EBTNodeResult::Failed;
	Phase = EWHChampionCombatPhaseType::Approach;
	NextMoveAt = 0.;
	return EBTNodeResult::InProgress;
}

bool UWHBTTask_ChampionCombat::StartAbility(AWHMonsterCharacterBase* Monster, FGameplayAbilitySpecHandle Handle)
{
	auto* ASC = Monster->GetAbilitySystemComponent();
	if (!ASC || !Handle.IsValid()) return false;
	const auto* Spec = ASC->FindAbilitySpecFromHandle(Handle);
	if (!Spec || Spec->IsActive()) return false;
	ControlledAI->StopMovement();
	Monster->GetCharacterMovement()->StopMovementImmediately();
	ActiveASC = ASC;
	ActiveHandle = Handle;
	bActionCancelled = false;
	AbilityEndedHandle = ASC->OnAbilityEnded.AddUObject(this, &ThisClass::OnAbilityEnded);
	if (!ASC->TryActivateAbility(Handle))
	{
		ClearActiveAbility(false);
		return false;
	}
	Spec = ASC->FindAbilitySpecFromHandle(Handle);
	if (!Spec || !Spec->IsActive())
	{
		ClearActiveAbility(false);
		return false;
	}
	return true;
}

void UWHBTTask_ChampionCombat::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	auto* AI = Cast<AWHMonsterAIController>(ControlledAI.Get());
	auto* Monster = AI ? Cast<AWHMonsterCharacterBase>(AI->GetPawn()) : nullptr;
	auto* Settings = Monster ? Monster->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
	if (!Monster || Monster->IsDead() || !Settings)
	{
		FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
		return;
	}
    // 현재 이동 속도 능력치를 읽어서 독 감속 등의 효과는 유지
    const auto* MoveASC = Monster->GetAbilitySystemComponent();
    const float StatSpeed = MoveASC ? MoveASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMoveSpeedAttribute()) : Settings->ApproachWalkSpeed;
    const auto SetWalkSpeed = [&](float Limit)
    {
        Monster->GetCharacterMovement()->MaxWalkSpeed = FMath::Min(FMath::Max(0.f, StatSpeed), FMath::Max(1.f, Limit));
    };
    const float PhaseSpeed = Settings->bPhaseTwo ? FMath::Max(1.f, Settings->PhaseTwoApproachSpeedMultiplier) : 1.f;
    Monster->GetCharacterMovement()->MaxWalkSpeed = FMath::Min(FMath::Max(0.f, StatSpeed), Settings->ApproachWalkSpeed) * PhaseSpeed;
    Settings->UpdatePhaseTwoRequest();
	const double Now = Monster->GetWorld()->GetTimeSeconds();
	auto* ChampionAI = Cast<AWHChampionAIController>(AI);
    AActor* CurrentTarget = ChampionAI ? ChampionAI->RefreshArenaTarget() : nullptr;
	if (Target.Get() != CurrentTarget)
	{
		// 타깃이 바뀌면 이전 대상을 향한 공격과 경로를 먼저 정리
		Cleanup();
		ControlledAI = AI;
		Target = CurrentTarget;
		Phase = EWHChampionCombatPhaseType::Approach;
		NextMoveAt = 0.;
		ProgressAt = Now;
		ProgressLocation = Monster->GetActorLocation();
	}
	if (!CurrentTarget)
	{
		// 교전이 끝나면 원래 위치로 복귀. 감지는 기존 컨트롤러가 계속 갱신
		if (Now >= NextMoveAt)
		{
			NextMoveAt = Now + 1.;
			if (const auto* BB = OwnerComp.GetBlackboardComponent())
				AI->MoveToLocation(BB->GetValueAsVector(TEXT("HomeLocation")), 40.f);
		}
		return;
	}
	AI->SetFocus(CurrentTarget);
    // 입장 연출 중에는 이동과 공격을 시작하지 않음
    if (Settings->IsEntrancePlaying())
    {
        AI->StopMovement();
        Monster->GetCharacterMovement()->StopMovementImmediately();
        ProgressAt = Now;
        ProgressLocation = Monster->GetActorLocation();
        return;
    }

	if (ActiveHandle.IsValid())
	{
		const auto* Spec = ActiveASC.IsValid() ? ActiveASC->FindAbilitySpecFromHandle(ActiveHandle) : nullptr;
        const auto* Charge = Spec ? Cast<UWHChampionChargeAbility>(Spec->GetPrimaryInstance()) : nullptr;
        // 벽에 넘어진 딜타임과 기상은 돌진 능력이 끝까지 관리. 일반 공격 타임아웃과 분리
        if (Spec && Spec->IsActive() && (Now < PhaseEndsAt || (Charge && Charge->IsResolvingWallFall()))) return;
		// 정상 종료와 취소를 구분. 정상 종료가 명중을 뜻하지는 않음
		const bool bCompleted = Spec && !Spec->IsActive() && !bActionCancelled;
        // 발차기 모션이 먼저 끝나도 밀어내는 중에는 다음 돌진을 시작하지 않음
        if (Phase == EWHChampionCombatPhaseType::KickFollowup && bCompleted && CurrentTarget && Now < PhaseEndsAt)
            if (const auto* Push = CurrentTarget->FindComponentByClass<UWHChampionPushComponent>(); Push && Push->IsPushing()) return;

        auto* MeleeInstance = Spec ? Cast<UWHChampionMeleeAbility>(Spec->GetPrimaryInstance()) : nullptr;
        const FGameplayAbilitySpecHandle FinishedHandle = ActiveHandle;
        // 일반 근접 공격의 회복까지 끝났을 때만 측후방 확인. 공격 도중이나 타임아웃 취소에는 끼워 넣지 않음
        const bool bKickFollowup = Phase == EWHChampionCombatPhaseType::Melee && bCompleted && MeleeInstance
            && MeleeInstance->ShouldFollowWithKick();
        const bool bQuickFollowup = Phase == EWHChampionCombatPhaseType::Melee && bCompleted && MeleeInstance
            && MeleeInstance->RequestQuickTurnFollowup(Monster, CurrentTarget);
        ClearActiveAbility(true);
        // 검 연계 패턴은 일반 단타 대응보다 먼저 발차기로 연결. 취소됐으면 간보기로 복귀
        if (bKickFollowup && StartAbility(Monster, Settings->GetPushKickHandle(Monster->GetAbilitySystemComponent())))
        {
            Phase = EWHChampionCombatPhaseType::KickFollowup;
            PhaseEndsAt = Now + FMath::Max(1.f, Settings->ActionTimeout);
            return;
        }
        if (Phase == EWHChampionCombatPhaseType::KickFollowup && bCompleted && Now >= Settings->NextApproachTime)
        {
            auto* ASC = Monster->GetAbilitySystemComponent();
            const auto ChargeHandle = Settings->GetApproachHandle(ASC);
            Settings->bKickChargeRequested = true;
            const bool bStarted = StartAbility(Monster, ChargeHandle);
            Settings->bKickChargeRequested = false;
            if (bStarted)
            {
                Settings->NextApproachTime = Now + FMath::Max(0.f, Settings->ApproachCooldown);
                Phase = EWHChampionCombatPhaseType::ApproachSkill;
                PhaseEndsAt = Now + FMath::Max(1.f, Settings->ActionTimeout);
                return;
            }
        }
        // 내려찍기는 착지 충격을 받은 뒤 회복 도중 후속 준비로 연결. 중간 포효는 생략
        if (Phase == EWHChampionCombatPhaseType::JumpSlam && bCompleted && Settings->bJumpSlamFollowWithCharge)
        {
            // 착지 후 상대가 실제로 남은 거리를 다시 검사. 근거리 상대에게 억지 돌진하지 않음
            const float FollowDistance = CurrentTarget ? FVector::Dist2D(Monster->GetActorLocation(), CurrentTarget->GetActorLocation()) : -1.f;
            auto* JumpASC = Monster->GetAbilitySystemComponent();
            const auto MeleeClass = Monster->GetMeleeAbilityClass();
            const auto* Melee = MeleeClass.GetDefaultObject();
            if (CurrentTarget && Melee && Melee->CanStartMeleeAttack(Monster, CurrentTarget))
            {
                const auto* JumpMeleeSpec = JumpASC ? JumpASC->FindAbilitySpecFromClass(MeleeClass) : nullptr;
                if (JumpMeleeSpec && StartAbility(Monster, JumpMeleeSpec->Handle))
                {
                    Phase = EWHChampionCombatPhaseType::Melee;
                    PhaseEndsAt = Now + FMath::Max(1.f, Settings->ActionTimeout);
                    return;
                }
            }
            const bool bChargeDistance = CurrentTarget && FollowDistance >= Settings->ApproachMinDistance
                && FollowDistance <= Settings->ApproachMaxDistance && AI->LineOfSightTo(CurrentTarget);
            Settings->bKickChargeRequested = true;
            Settings->bJumpChargeRequested = bChargeDistance;
            const bool bStarted = bChargeDistance && StartAbility(Monster, Settings->GetApproachHandle(JumpASC));
            Settings->bJumpChargeRequested = false;
            Settings->bKickChargeRequested = false;
            if (bStarted)
            {
                Settings->NextApproachTime = Now + FMath::Max(0.f, Settings->ApproachCooldown);
                Phase = EWHChampionCombatPhaseType::ApproachSkill;
                PhaseEndsAt = Now + FMath::Max(1.f, Settings->ActionTimeout);
                return;
            }
        }
        if (bQuickFollowup)
        {
            const bool bStarted = StartAbility(Monster, FinishedHandle);
            MeleeInstance->ClearQuickTurnRequest();
            if (bStarted)
            {
                // 준비 모션은 그대로 재생하고 간보기만 생략. 단타 종료 뒤에는 다시 간보기로 복귀
                Phase = EWHChampionCombatPhaseType::Melee;
                PhaseEndsAt = Now + FMath::Max(1.f, Settings->ActionTimeout);
                return;
            }
        }
		if (Phase == EWHChampionCombatPhaseType::ApproachSkill && bCompleted
            && Settings->LastChargeResult == EWHChampionChargeResult::TimedOut
			&& StartAbility(Monster, Settings->GetChargeFollowupHandle(Monster->GetAbilitySystemComponent())))
		{
			// 돌진과 발구르기는 한 패턴. 중간에 일반 근접 공격을 끼우지 않음
			Phase = EWHChampionCombatPhaseType::ChargeFollowup;
			PhaseEndsAt = Now + FMath::Max(1.f, Settings->ActionTimeout);
			return;
		}
		Phase = EWHChampionCombatPhaseType::Watch;
		PhaseEndsAt = Now + FMath::FRandRange(FMath::Max(.1f, Settings->WatchMinDuration),
			FMath::Max(Settings->WatchMinDuration, Settings->WatchMaxDuration));
		StrafeSign = FMath::RandBool() ? 1.f : -1.f;
		NextMoveAt = 0.;
		ProgressAt = Now;
		ProgressLocation = Monster->GetActorLocation();
	}

    // 앞의 연계 분기가 모두 끝난 지점. 검→발차기→돌진 및 넘어짐·기상 중간에는 전환하지 않음
    if (Settings->IsPhaseTwoPending() && Settings->PhaseTwoRoarMontage.LoadSynchronous())
    {
        if (StartAbility(Monster, Settings->GetPhaseTwoHandle(Monster->GetAbilitySystemComponent())))
        {
            Phase = EWHChampionCombatPhaseType::PhaseTwoRoar;
            PhaseEndsAt = Now + Settings->PhaseTwoRoarMontage.Get()->GetPlayLength()
                / FMath::Max(.1f, Settings->PhaseTwoRoarPlayRate) + 2.f;
            return;
        }
    }
    // 패턴 연계·페이즈 전환을 우선 처리한 뒤, 여유 행동 중에만 장판 회피 검사.
    if (!ActiveHandle.IsValid() && (Phase == EWHChampionCombatPhaseType::Approach || Phase == EWHChampionCombatPhaseType::Watch))
    {
        auto* DodgeASC = Monster->GetAbilitySystemComponent();
        const auto DodgeHandle = Settings->GetBackstepHandle(DodgeASC);
        const auto* DodgeSpec = DodgeASC ? DodgeASC->FindAbilitySpecFromHandle(DodgeHandle) : nullptr;
        auto* Dodge = DodgeSpec ? Cast<UWHChampionBackstepAbility>(DodgeSpec->GetPrimaryInstance()) : nullptr;
        if (Dodge && Dodge->PollThreat(Monster, Settings))
        {
            FVector SafeDestination;
            const bool bSafeBackstep = Dodge->FindSafeDestination(Monster, Settings, SafeDestination);
            if (bSafeBackstep && StartAbility(Monster,DodgeHandle))
            {
                Phase = EWHChampionCombatPhaseType::Watch;
                PhaseEndsAt = Now + Settings->BackstepMontage.Get()->GetPlayLength()/FMath::Max(.1f,Settings->BackstepPlayRate)+1.f;
                return;
            }
            // 뒤로 못 피할 때만 반격 돌진. 장판이 생겼다고 기존 쿨타임을 초기화하거나 공격을 끊지는 않는다.
            const float ChargeDistance = FVector::Dist2D(Monster->GetActorLocation(), CurrentTarget->GetActorLocation());
            if (!bSafeBackstep && Settings->bEnableHazardCharge && Now >= Settings->NextApproachTime
                && ChargeDistance >= Settings->ApproachMinDistance && ChargeDistance <= Settings->ApproachMaxDistance
                && AI->LineOfSightTo(CurrentTarget))
            {
                Settings->bHazardChargeRequested = true;
                const bool bStarted = StartAbility(Monster, Settings->GetApproachHandle(DodgeASC));
                Settings->bHazardChargeRequested = false;
                if (bStarted)
                {
                    Dodge->ConsumeThreatResponse(Settings);
                    Settings->NextApproachTime = Now + FMath::Max(0.f, Settings->ApproachCooldown);
                    Phase = EWHChampionCombatPhaseType::ApproachSkill;
                    PhaseEndsAt = Now + FMath::Max(1.f, Settings->ActionTimeout);
                    UE_LOG(LogTemp, Log, TEXT("[ChampionHazard] Backstep blocked; charge response at %.3f"), Now);
                    return;
                }
            }
        }
    }
	const float Distance = FVector::Dist2D(Monster->GetActorLocation(), CurrentTarget->GetActorLocation());
	if (Phase == EWHChampionCombatPhaseType::Watch && Now < PhaseEndsAt
		&& Distance < FMath::Max(Settings->WatchDistance * 2.f, Settings->ApproachMinDistance))
	{
		SetWalkSpeed(Settings->WatchWalkSpeed);
		if (Now < NextMoveAt) return;
		NextMoveAt = Now + .7;
		const FVector Away = (Monster->GetActorLocation() - CurrentTarget->GetActorLocation()).GetSafeNormal2D();
		const FVector Side(-Away.Y, Away.X, 0.f);
		const FVector Wanted = CurrentTarget->GetActorLocation() + Away * Settings->WatchDistance
			+ Side * StrafeSign * Settings->StrafeStep;
		auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Monster->GetWorld());
		FNavLocation Projected;
		// 걸을 수 있는 바닥만 선택. 벽·낭떠러지로 강제로 위치를 옮기지 않음
		if (Nav && Nav->ProjectPointToNavigation(Wanted, Projected, FVector(80.f, 80.f, 150.f)))
			AI->MoveToLocation(Projected.Location, 25.f, false, true, true, true, nullptr, false);
		else
		{
			AI->StopMovement();
			StrafeSign *= -1.f;
		}
		return;
	}

    // 3연속은 2페이즈의 독립 패턴. 간보기 이후에만 선택하고 끝나면 기존 간보기로 복귀.
    if (Settings->bPhaseTwo && Settings->bEnableTripleStomp && Settings->CombatArena
        && Now >= Settings->NextTripleStompTime && FVector::Dist2D(Monster->GetMesh()->GetSocketLocation(TEXT("Ankle_L")), CurrentTarget->GetActorLocation())
            <= WHChampionPatternDistance::StompStartRange(Settings->TripleStompStartDistance, Settings->TripleStompFirstRadius))
    {
        Settings->NextTripleStompTime = Now + 1.;
        if (FMath::FRand() < FMath::Clamp(Settings->TripleStompSelectionChance,0.f,1.f)
            && StartAbility(Monster,Settings->GetTripleStompHandle(Monster->GetAbilitySystemComponent())))
        {
            Settings->NextTripleStompTime = Now + FMath::Max(12.f,Settings->TripleStompCooldown);
            Phase = EWHChampionCombatPhaseType::TripleStomp;
            PhaseEndsAt = Now + UWHChampionTripleStompAbility::PlaybackDuration(Settings->TripleStompMontage.Get()->GetPlayLength(),
                Settings->TripleStompFirstToSecondInterval,Settings->TripleStompSecondToThirdInterval) + 2.f;
            return;
        }
    }
    // 간보기가 끝났을 때 한 번 선택. 1페이즈에서는 후보에도 넣지 않음
    if (Settings->bPhaseTwo && Settings->bEnableJumpSlam && Now >= Settings->NextJumpSlamTime
        && Distance >= Settings->JumpSlamMinDistance && Distance <= Settings->JumpSlamMaxDistance
        && AI->LineOfSightTo(CurrentTarget))
    {
        // 선택 실패도 짧게 대기해서 매 프레임 확률을 다시 뽑지 않음
        Settings->NextJumpSlamTime = Now + 1.;
        if (FMath::FRand() < FMath::Clamp(Settings->JumpSlamSelectionChance, 0.f, 1.f)
            && StartAbility(Monster, Settings->GetJumpSlamHandle(Monster->GetAbilitySystemComponent())))
        {
            Settings->NextJumpSlamTime = Now + FMath::Max(.1f, Settings->JumpSlamCooldown);
            Phase = EWHChampionCombatPhaseType::JumpSlam;
            PhaseEndsAt = Now + FMath::Max(Settings->ActionTimeout, 2.f + (Settings->JumpSlamMontage.Get()->GetPlayLength() + FMath::Max3(Settings->JumpSlamNearFlightTime, Settings->JumpSlamReferenceFlightTime, Settings->JumpSlamFarFlightTime)) / FMath::Max(.1f, Settings->JumpSlamPlayRate));
            return;
        }
    }
	Phase = EWHChampionCombatPhaseType::Approach;
	auto* ASC = Monster->GetAbilitySystemComponent();
	// 휘두르기, 내려찍기, 연속 공격 선택은 기존 근접 능력의 패턴 설정 사용
	const auto MeleeClass = Monster->GetMeleeAbilityClass();
	const auto* Melee = MeleeClass.GetDefaultObject();
    const auto* MeleeSpec = ASC ? ASC->FindAbilitySpecFromClass(MeleeClass) : nullptr;
    const auto* ChampionMelee = MeleeSpec ? Cast<UWHChampionMeleeAbility>(MeleeSpec->GetPrimaryInstance()) : nullptr;
    // CDO에는 개별 보스의 직전 패턴·쿨타임이 없으므로 실제 능력 인스턴스를 먼저 검사한다.
    // 후보가 없으면 아래 접근 이동으로 넘어가 다른 근접기가 닿는 거리까지 좁힌다.
    if (Melee && (ChampionMelee ? ChampionMelee->CanStartAvailableMeleeAttack(Monster, CurrentTarget)
        : Melee->CanStartMeleeAttack(Monster, CurrentTarget)))
	{
		const auto* Spec = ASC ? ASC->FindAbilitySpecFromClass(MeleeClass) : nullptr;
		if (Spec && StartAbility(Monster, Spec->Handle))
		{
			Phase = EWHChampionCombatPhaseType::Melee;
			PhaseEndsAt = Now + FMath::Max(1.f, Settings->ActionTimeout);
			return;
		}
		// 설정 누락·쿨다운이면 재생을 매 프레임 재요청하지 않고 잠깐 간보기
		Phase = EWHChampionCombatPhaseType::Watch;
		PhaseEndsAt = Now + .5;
		return;
	}
	if (Distance >= Settings->ApproachMinDistance && Distance <= Settings->ApproachMaxDistance
		&& Now >= Settings->NextApproachTime && AI->LineOfSightTo(CurrentTarget))
	{
		if (StartAbility(Monster, Settings->GetApproachHandle(ASC)))
		{
			Settings->NextApproachTime = Now + FMath::Max(0.f, Settings->ApproachCooldown);
			Phase = EWHChampionCombatPhaseType::ApproachSkill;
			PhaseEndsAt = Now + FMath::Max(1.f, Settings->ActionTimeout);
			return;
		}
	}
	if (FVector::Dist2D(ProgressLocation, Monster->GetActorLocation()) > 30.f)
	{
		ProgressLocation = Monster->GetActorLocation();
		ProgressAt = Now;
	}
	// 막힌 곳에서는 이동 경로만 갱신. 방 안의 대상은 계속 유지
	if (Now - ProgressAt > 4.)
	{
        // 보스방 안에서는 길이 막혀도 대상을 버리지 않고 경로만 다시 요청
        AI->StopMovement();
        NextMoveAt = 0.;
        ProgressAt = Now;
        ProgressLocation = Monster->GetActorLocation();
		return;
	}
	if (Now >= NextMoveAt)
	{
		NextMoveAt = Now + .5;
		AI->MoveToActor(CurrentTarget, 80.f, false, true, true, nullptr, false);
	}
}

void UWHBTTask_ChampionCombat::Cleanup()
{
	ClearActiveAbility(true);
	if (ControlledAI.IsValid())
	{
		ControlledAI->StopMovement();
		ControlledAI->ClearFocus(EAIFocusPriority::Gameplay);
	}
	Target.Reset();
	ControlledAI.Reset();
}

void UWHBTTask_ChampionCombat::OnAbilityEnded(const FAbilityEndedData& Data)
{
	if (Data.AbilitySpecHandle == ActiveHandle) bActionCancelled = Data.bWasCancelled;
}

void UWHBTTask_ChampionCombat::ClearActiveAbility(bool bCancel)
{
	const auto Handle = ActiveHandle;
	ActiveHandle = {};
	if (ActiveASC.IsValid())
	{
		// 취소하면서 종료 알림이 다시 들어오지 않도록 먼저 연결 해제
		ActiveASC->OnAbilityEnded.Remove(AbilityEndedHandle);
		if (bCancel && Handle.IsValid()) ActiveASC->CancelAbilityHandle(Handle);
	}
	AbilityEndedHandle.Reset();
	ActiveASC.Reset();
}

EBTNodeResult::Type UWHBTTask_ChampionCombat::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
	Cleanup();
	return EBTNodeResult::Aborted;
}

void UWHBTTask_ChampionCombat::OnTaskFinished(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, EBTNodeResult::Type Result)
{
	Cleanup();
	Super::OnTaskFinished(OwnerComp, NodeMemory, Result);
}
