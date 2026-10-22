


#include "WHBTService_CheckGuardThreat.h"

#include "AbilitySystemComponent.h"
#include "GameplayAbilitySpec.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"

#include "WH/Characters/WHCharacter.h"
#include "WH/AbilitySystem/Ability/WHAbility_BasicAttack.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Monster/AI/WHMonsterAIController.h"

namespace WHGuardThreatBB
{
    const FName ShouldGuard(TEXT("ShouldGuard"));
}

UWHBTService_CheckGuardThreat::UWHBTService_CheckGuardThreat()
{
    NodeName = TEXT("Check Guard Threat");

    // 몬스터마다 감지 상태 분리
    bCreateNodeInstance = true;
    bNotifyBecomeRelevant = true;
    bNotifyCeaseRelevant = true;
    bNotifyTick = true;

    Interval = 0.05f;
    RandomDeviation = 0.f;
}

void UWHBTService_CheckGuardThreat::OnBecomeRelevant(
    UBehaviorTreeComponent& OwnerComp,
    uint8* NodeMemory)
{
    Super::OnBecomeRelevant(OwnerComp, NodeMemory);

    ResetObservation();

    if (UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent())
    {
        BB->SetValueAsBool(WHGuardThreatBB::ShouldGuard, false);
    }
}

void UWHBTService_CheckGuardThreat::OnCeaseRelevant(
    UBehaviorTreeComponent& OwnerComp,
    uint8* NodeMemory)
{
    ResetObservation();

    if (UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent())
    {
        BB->SetValueAsBool(WHGuardThreatBB::ShouldGuard, false);
    }

    Super::OnCeaseRelevant(OwnerComp, NodeMemory);
}

void UWHBTService_CheckGuardThreat::TickNode(
    UBehaviorTreeComponent& OwnerComp,
    uint8* NodeMemory,
    float DeltaSeconds)
{
    Super::TickNode(OwnerComp, NodeMemory, DeltaSeconds);

    UBlackboardComponent* BB = OwnerComp.GetBlackboardComponent();

    AWHMonsterAIController* AI =
        Cast<AWHMonsterAIController>(OwnerComp.GetAIOwner());

    AWHMonsterCharacterBase* Monster = AI
        ? Cast<AWHMonsterCharacterBase>(AI->GetPawn())
        : nullptr;

    AWHCharacter* Player = AI
        ? Cast<AWHCharacter>(AI->GetCombatTarget())
        : nullptr;

    if (!BB)
    {
        ResetObservation();
        return;
    }

    if (!IsValid(Monster) || !Monster->HasAuthority()
        || Monster->IsDead()
        || !IsValid(Player) || Player->IsDead())
    {
        ResetObservation();
        BB->SetValueAsBool(WHGuardThreatBB::ShouldGuard, false);
        return;
    }

    // 대상이 바뀌면 이전 대상에 대한 방어 요청 취소
    if (ObservedTarget.Get() != Player)
    {
        ResetObservation();
        ObservedTarget = Player;

        BB->SetValueAsBool(WHGuardThreatBB::ShouldGuard, false);
    }

    // 시작한 방어의 유지 시간은 Guard 태스크가 관리
    if (Monster->IsBlocking())
    {
        return;
    }

    // 기본 공격이 끝나면 다음 공격을 감지할 수 있게 초기화
    if (!IsBasicAttackActive(Player))
    {
        bAttackHandled = false;
        bReactionPending = false;
        ReactionReadyTime = 0.0;

        BB->SetValueAsBool(WHGuardThreatBB::ShouldGuard, false);
        return;
    }

    // 내 공격이나 경직을 끊어서 방어하지 않음
    // 반응 대기 중 공격 방향이 바뀌어도 취소
    if (!Monster->CanStartBlocking()
        || !IsThreateningMonster(Monster, Player))
    {
        bReactionPending = false;
        BB->SetValueAsBool(WHGuardThreatBB::ShouldGuard, false);
        return;
    }

    const double Now = Monster->GetWorld()->GetTimeSeconds();

    // 이미 요청했다면 태스크가 처리할 때까지 유지
    if (BB->GetValueAsBool(WHGuardThreatBB::ShouldGuard))
    {
        return;
    }

    if (bReactionPending)
    {
        if (Now < ReactionReadyTime)
        {
            return;
        }

        bReactionPending = false;

        const float Cooldown = FMath::IsFinite(GuardCooldown)
            ? FMath::Max(0.f, GuardCooldown)
            : 2.f;

        NextGuardAllowedTime = Now + Cooldown;

        // 상태를 먼저 정리한 뒤 BT 전환 요청
        BB->SetValueAsBool(WHGuardThreatBB::ShouldGuard, true);
        return;
    }

    // 같은 공격 상태에서는 확률을 다시 추첨하지 않음
    if (bAttackHandled)
    {
        return;
    }

    bAttackHandled = true;

    if (Now < NextGuardAllowedTime)
    {
        return;
    }

    const float Chance = FMath::IsFinite(GuardChance)
        ? FMath::Clamp(GuardChance, 0.f, 1.f)
        : 0.f;

    if (Chance <= 0.f
        || (Chance < 1.f && FMath::FRand() >= Chance))
    {
        return;
    }

    const float MinDelay = FMath::IsFinite(ReactionDelayMin)
        ? FMath::Max(0.f, ReactionDelayMin)
        : 0.05f;

    const float MaxDelay = FMath::IsFinite(ReactionDelayMax)
        ? FMath::Max(MinDelay, ReactionDelayMax)
        : MinDelay;

    ReactionReadyTime =
        Now + FMath::FRandRange(MinDelay, MaxDelay);

    bReactionPending = true;
}

bool UWHBTService_CheckGuardThreat::IsBasicAttackActive(
    const AWHCharacter* Player) const
{
    if (!IsValid(Player))
    {
        return false;
    }

    UAbilitySystemComponent* ASC =
        Player->GetAbilitySystemComponent();

    if (!ASC)
    {
        return false;
    }

    // 공통 공격 태그만 보지 않고 실제 기본 공격 어빌리티 확인
    for (const FGameplayAbilitySpec& Spec :
        ASC->GetActivatableAbilities())
    {
        if (Spec.IsActive()
            && Spec.Ability
            && Spec.Ability->IsA(
                UWHAbility_BasicAttack::StaticClass()))
        {
            return true;
        }
    }

    return false;
}

bool UWHBTService_CheckGuardThreat::IsThreateningMonster(
    const AWHMonsterCharacterBase* Monster,
    const AWHCharacter* Player) const
{
    if (!IsValid(Monster) || !IsValid(Player))
    {
        return false;
    }

    if (!FMath::IsFinite(ThreatCheckDistance)
        || !FMath::IsFinite(ThreatHalfWidth)
        || !FMath::IsFinite(GuardViewHalfAngle)
        || !FMath::IsFinite(Player->GetAttackFacingYaw()))
    {
        return false;
    }

    const UCapsuleComponent* MonsterCapsule =
        Monster->GetCapsuleComponent();

    const UCapsuleComponent* PlayerCapsule =
        Player->GetCapsuleComponent();

    if (!MonsterCapsule || !PlayerCapsule)
    {
        return false;
    }

    FVector PlayerToMonster =
        Monster->GetActorLocation() - Player->GetActorLocation();

    // 층이 크게 다른 대상의 공격에는 반응하지 않음
    const float HeightAllowance =
        MonsterCapsule->GetScaledCapsuleHalfHeight()
        + PlayerCapsule->GetScaledCapsuleHalfHeight();

    if (FMath::Abs(PlayerToMonster.Z) > HeightAllowance)
    {
        return false;
    }

    PlayerToMonster.Z = 0.f;

    const float MaxDistance =
        FMath::Max(0.f, ThreatCheckDistance);

    if (PlayerToMonster.SizeSquared()
        > FMath::Square(MaxDistance))
    {
        return false;
    }

    // 캐릭터 몸 방향 대신 실제 공격에 사용하는 방향
    const FVector AttackForward =
        FRotator(0.f, Player->GetAttackFacingYaw(), 0.f).Vector();

    const float ForwardDistance =
        FVector::DotProduct(PlayerToMonster, AttackForward);

    // 공격자 뒤에 있는 몬스터는 제외
    if (ForwardDistance <= 0.f)
    {
        return false;
    }

    const FVector SideOffset =
        PlayerToMonster - AttackForward * ForwardDistance;

    const float AllowedWidth =
        FMath::Max(0.f, ThreatHalfWidth)
        + MonsterCapsule->GetScaledCapsuleRadius();

    if (SideOffset.SizeSquared() > FMath::Square(AllowedWidth))
    {
        return false;
    }

    // 몬스터도 자기 정면에서 보이는 공격에만 반응
    const FVector ToPlayer =
        (-PlayerToMonster).GetSafeNormal();

    const FVector MonsterForward =
        Monster->GetActorForwardVector().GetSafeNormal2D();

    const float MinFacingDot = FMath::Cos(
        FMath::DegreesToRadians(
            FMath::Clamp(GuardViewHalfAngle, 0.f, 180.f)));

    if (FVector::DotProduct(MonsterForward, ToPlayer)
        < MinFacingDot)
    {
        return false;
    }

    AWHMonsterAIController* AI =
        Cast<AWHMonsterAIController>(Monster->GetController());

    // 벽 너머에서 하는 공격에는 반응하지 않음
    return AI && AI->LineOfSightTo(Player);
}

void UWHBTService_CheckGuardThreat::ResetObservation()
{
    ObservedTarget.Reset();
    bAttackHandled = false;
    bReactionPending = false;
    ReactionReadyTime = 0.0;

    // 서비스가 다시 활성화돼도 쿨다운은 유지
}