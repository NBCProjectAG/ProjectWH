#include "WHLichCombatAI.h"
#include "WHLichDeadWave.h"
#include "WHChampionArena.h"
#include "Components/BoxComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

#include "WHLichOrb.h"
#include "WHLichPhaseOneWalk.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Monster/Banshee/WHBansheeCursedRain.h"
#include "WH/Monster/Banshee/WHBansheePullComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardData.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/Composites/BTComposite_Sequence.h"
#include "BehaviorTree/Tasks/BTTask_Wait.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"

bool UWHLichCombatAI::GetArenaGroundCenter(FVector& GroundCenter) const
{
    GroundCenter = FVector::ZeroVector;
    const auto* Character = Cast<ACharacter>(GetOwner());
    if (!Character || !IsValid(CombatArena) || !CombatArena->Bounds) return false;
    const auto* Box = CombatArena->Bounds.Get();
    const FVector Center = Box->GetComponentLocation();
    const FVector Up = FVector::UpVector;
    const float HalfHeight = Box->Bounds.BoxExtent.Z;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(LichArenaCenter), false, Character);
    Query.AddIgnoredActor(CombatArena.Get());
    FCollisionObjectQueryParams GroundObjects;
    GroundObjects.AddObjectTypesToQuery(ECC_WorldStatic);
    GroundObjects.AddObjectTypesToQuery(ECC_WorldDynamic);
    TArray<FHitResult> Hits;
    GetWorld()->LineTraceMultiByObjectType(Hits, Center + Up * HalfHeight, Center - Up * (HalfHeight + 10.f), GroundObjects, Query);
    for (const FHitResult& Hit : Hits)
    {
        if (Hit.ImpactPoint.Z > Center.Z + Character->GetCharacterMovement()->MaxStepHeight ||
            !Character->GetCharacterMovement()->IsWalkable(Hit)) continue;
        GroundCenter = Hit.ImpactPoint;
        return true;
    }
    return false;
}

void AWHLichCombatController::OnPossess(APawn* InPawn)
{
    Super::OnPossess(InPawn);
    CombatTree=NewObject<UBehaviorTree>(this);
    CombatTree->BlackboardAsset=LoadObject<UBlackboardData>(nullptr,TEXT("/Game/WH/Monster/AI/BB_WHMonster.BB_WHMonster"));
    auto* Root=NewObject<UBTComposite_Sequence>(CombatTree);
    CombatTree->RootNode=Root;
    auto* Wait=NewObject<UBTTask_Wait>(Root);
    Wait->WaitTime=.1f;
    Wait->RandomDeviation=0.f;
    Root->Children.AddDefaulted_GetRef().ChildTask=Wait;
    Root->Children.AddDefaulted_GetRef().ChildTask=NewObject<UWHBTTask_LichPlan>(Root);
    Root->Children.AddDefaulted_GetRef().ChildTask=NewObject<UWHBTTask_LichExecute>(Root);
    RunBehaviorTree(CombatTree);
}

void AWHLichCombatController::OnUnPossess()
{
    if (APawn* Controlled=GetPawn())
        if (auto* AI=Controlled->FindComponentByClass<UWHLichCombatAI>()) AI->StopCombat();
    Super::OnUnPossess();
}
static UWHLichCombatAI* GetLichAI(UBehaviorTreeComponent& Tree)
{
    const auto* Controller=Tree.GetAIOwner();
    APawn* Pawn=Controller ? Controller->GetPawn() : nullptr;
    return Pawn ? Pawn->FindComponentByClass<UWHLichCombatAI>() : nullptr;
}
UWHBTTask_LichPlan::UWHBTTask_LichPlan(){NodeName=TEXT("전황 평가 및 계획");}
UWHBTTask_LichExecute::UWHBTTask_LichExecute(){NodeName=TEXT("계획의 첫 행동 실행");}
EBTNodeResult::Type UWHBTTask_LichPlan::ExecuteTask(UBehaviorTreeComponent& Tree,uint8*)
{
    auto* AI=GetLichAI(Tree);
    return AI && AI->Plan() ? EBTNodeResult::Succeeded : EBTNodeResult::Failed;
}
EBTNodeResult::Type UWHBTTask_LichExecute::ExecuteTask(UBehaviorTreeComponent& Tree,uint8*)
{
    if (auto* AI=GetLichAI(Tree)) {AI->Execute(); return EBTNodeResult::Succeeded;}
    return EBTNodeResult::Failed;
}

UWHLichCombatAI::UWHLichCombatAI()
{
    PrimaryComponentTick.bCanEverTick = true;
}

void UWHLichCombatAI::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    const auto* Boss = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Boss || Boss->IsDead() || !Target.IsValid() || !Spells || !Spells->CanChooseSpell()
        || (ActiveSkill && ActiveSkill->IsSkillRunning())) return;

    const FVector Direction = (Target->GetActorLocation() - Boss->GetActorLocation()).GetSafeNormal2D();
    if (Direction.IsNearlyZero()) return;
    FRotator Rotation = Boss->GetActorRotation();
    const float Error = FMath::FindDeltaAngleDegrees(Rotation.Yaw, Direction.Rotation().Yaw - 90.f);
    const float MaxStep = FMath::Max(1.f, FacingTurnRate) * DeltaTime;
    Rotation.Yaw += FMath::Clamp(Error * (1.f - FMath::Exp(-7.f * DeltaTime)), -MaxStep, MaxStep);
    GetOwner()->SetActorRotation(Rotation);
}

void UWHLichCombatAI::BeginPlay()
{
    Super::BeginPlay();
    SetComponentTickEnabled(GetOwner()->HasAuthority());
    Spells=GetOwner()->FindComponentByClass<UWHLichOrbCast>();
    Walk=GetOwner()->FindComponentByClass<UWHLichPhaseOneWalk>();
    Rain=GetOwner()->FindComponentByClass<UWHBansheeCursedRainComponent>();
    TArray<UWHLichPlannedSkill*> Attached;
    GetOwner()->GetComponents(Attached);
    for (auto* Skill:Attached) Skills.Add(Skill);
}
void UWHLichCombatAI::StopCombat()
{
    if (Walk) Walk->RequestWalkVelocity(FVector::ZeroVector);
    if (ActiveSkill && ActiveSkill->IsSkillRunning()) ActiveSkill->CancelSkill();
    ActiveSkill=nullptr;
    Target.Reset();
}

bool UWHLichCombatAI::Plan()
{
    auto* Boss=Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Boss || Boss->IsDead() || !Spells || !Spells->CanChooseSpell())
    {
        StopCombat();
        return false;
    }
    const double Now=GetWorld()->GetTimeSeconds();
    if (ActiveSkill)
    {
        if (ActiveSkill->IsSkillRunning()) return false;
        ActiveSkill=nullptr;
        ExtraRecovery=Now+Spells->Cooldown;
    }
    if (Now<ExtraRecovery) return false;

    TArray<APawn*,TInlineAllocator<4>> Players;
    const float Detection=FMath::Max(NoticeRange,Spells->CastRange);
    const auto Dead=FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"));
    for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
    {
        APawn* Pawn=It->Get() ? It->Get()->GetPawn() : nullptr;
        auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);
        if (IsValid(Pawn) && ASC && !ASC->HasMatchingGameplayTag(Dead)
            && FVector::DistSquared2D(Pawn->GetActorLocation(),Boss->GetActorLocation())<=FMath::Square(Detection))
            Players.Add(Pawn);
    }

    // Search per target. Range is a predicted horizontal distance; Grip and Fired are facts.
    // Only the first action is committed. Predicted grip must be observed before a follow-up.
    struct FState { float Range; bool Grip; bool Fired; };
    struct FEdge { FStep Step; float Range; bool NeedsGrip; bool ProducesGrip; float Cost; };
    float Best=MAX_flt;
    Target.Reset();
    for (APawn* Pawn:Players)
    {
        const FVector Pos=Pawn->GetActorLocation();
        const float Distance=FVector::Dist2D(Boss->GetActorLocation(),Pos);
        auto* Character=Cast<ACharacter>(Pawn);
        const auto* Field=Rain ? Rain->ActiveRain.Get() : nullptr;
        const auto* Hand=Character && Field ? UWHBansheePullComponent::FindHand(Character,Field) : nullptr;
        const bool Gripped=Hand && Now>=Hand->PullStartsAt && Field->IsLegWrapActiveFor(Character);
        const bool Cluster=Rain && Players.ContainsByPredicate([&](APawn* Other){
            return Other!=Pawn && FVector::DistSquared2D(Pos,Other->GetActorLocation())<FMath::Square(Rain->Radius);
        });
        const bool CanRain=Rain && Spells->CanUseRain();
        TArray<FEdge,TInlineAllocator<8>> Edges;
        if (CanRain) Edges.Add({{EAction::Rain},Rain->CastRange,false,true,1.f});
        Edges.Add({{EAction::Orb},Spells->CastRange,false,false,2.f});
        for (UWHLichPlannedSkill* Skill:Skills)
            if (IsValid(Skill) && Skill->IsActive() && Skill->CanPlanFor(Pawn))
                Edges.Add({{EAction::Extra,Skill},Skill->Range,Skill->bNeedsGrip,false,FMath::Max(.1f,Skill->Cost)});

        FCollisionQueryParams Q(SCENE_QUERY_STAT(LichSpellSight),false,Boss);
        Q.AddIgnoredActor(Pawn);
        const bool Visible=!GetWorld()->LineTraceTestByChannel(Boss->GetMesh()->GetSocketLocation(TEXT("hand_r")),Pos,ECC_Visibility,Q);
        auto Search=[&](auto&& Self,FState State,int Depth,float Cost,FStep First)->void
        {
            if (State.Fired)
            {
                // Prefer exploiting a real opening, or making one when a rain cast can catch a group.
                const auto* Wave=Cast<UWHLichDeadWave>(First.Skill);
                const bool CanSweepGroup=Wave && Wave->CoversGroup(Pawn);
                const float Penalty=(State.Grip || CanSweepGroup) ? 0.f : ((Cluster || bLastWasOrb || Field) ? 8.f : 0.f);
                const float Score=Cost+Penalty+Distance/FMath::Max(1.f,Detection);
                if (Score<Best) {Best=Score;Target=Pawn;NextStep=First;}
                return;
            }
            if (Depth==3) return;
            for (const FEdge& Edge:Edges)
            {
                if ((Edge.NeedsGrip && !State.Grip) || (Edge.ProducesGrip && State.Grip)) continue;
                if (State.Range>Edge.Range)
                {
                    if (!Walk) continue;
                    FState Closer=State;
                    Closer.Range=Edge.Range;
                    Self(Self,Closer,Depth+1,Cost+1.f+(State.Range-Edge.Range)/FMath::Max(1.f,ApproachSpeed),
                         Depth ? First : FStep{EAction::Approach});
                    continue;
                }
                if (!Visible) continue;
                if (Edge.Step.Action==EAction::Rain && Depth==0 && !Rain->CanTargetForCast(Boss,Pawn)) continue;
                FState After=State;
                After.Grip|=Edge.ProducesGrip;
                After.Fired=!Edge.ProducesGrip;
                Self(Self,After,Depth+1,Cost+Edge.Cost,Depth ? First : Edge.Step);
            }
        };
        Search(Search,{Distance,Gripped,false},0,0.f,{EAction::Approach});
    }
    if (auto* Controller=Cast<AAIController>(Boss->GetController()))
        if (auto* Blackboard=Controller->GetBlackboardComponent())
            Blackboard->SetValueAsObject(TEXT("TargetActor"),Target.Get());
    if (!Target.IsValid()) {StopCombat();return false;}
    return true;
}
void UWHLichCombatAI::Execute()
{
    APawn* Pawn=Target.Get();
    if (!Pawn || !Spells) return;
    const double Now=GetWorld()->GetTimeSeconds();
    const FVector Direction=(Pawn->GetActorLocation()-GetOwner()->GetActorLocation()).GetSafeNormal2D();
    const FRotator Facing(0,Direction.Rotation().Yaw-90.f,0);
    if (NextStep.Action==EAction::Approach)
    {
        if (Walk) Walk->RequestWalkVelocity(HasStepSpace(Direction) ? Direction*ApproachSpeed : FVector::ZeroVector);
        return;
    }
    if (Walk) Walk->RequestWalkVelocity(FVector::ZeroVector);
    if (FMath::Abs(FMath::FindDeltaAngleDegrees(GetOwner()->GetActorRotation().Yaw,Facing.Yaw))>4.f) return;
    if (NextStep.Action==EAction::Rain) {if (Spells->TryCastRain(Pawn,Now)) bLastWasOrb=false;}
    else if (NextStep.Action==EAction::Orb) {if (Spells->CastAt(Pawn)) bLastWasOrb=true;}
    else if (NextStep.Skill && NextStep.Skill->StartSkill(Pawn)) ActiveSkill=NextStep.Skill;
}

bool UWHLichCombatAI::HasStepSpace(const FVector& Direction) const
{
    const auto* Character=CastChecked<ACharacter>(GetOwner());
    const FVector Feet=Character->GetActorLocation()-FVector(0,0,Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    const FVector Ahead=Feet+Direction*55.f;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(LichFootwork),false,Character);
    Q.AddIgnoredActor(Target.Get());
    return !GetWorld()->SweepTestByChannel(Feet+FVector(0,0,70),Ahead+FVector(0,0,70),FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(24.f),Q)
        && GetWorld()->LineTraceTestByChannel(Ahead+FVector(0,0,40),Ahead-FVector(0,0,55),ECC_Visibility,Q);
}
