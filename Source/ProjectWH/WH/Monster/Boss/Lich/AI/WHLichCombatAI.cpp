#include "WHLichCombatAI.h"
#include "WH/Monster/Audio/WHMonsterAudioComponent.h"
#include "WH/Monster/Boss/Lich/Skills/WHLichFingerFlick.h"
#include "WH/Monster/Boss/Lich/Skills/WHLichHoverRetreat.h"
#include "WH/Monster/Boss/Lich/Skills/WHLichRoyalSeal.h"
#include "WH/Monster/Boss/Lich/Skills/WHLichScythe.h"
#include "WH/Core/WHGameState.h"
#include "WH/Monster/Boss/Lich/PhaseTwo/WHLichCocoon.h"
#include "WH/Monster/Boss/Lich/Skills/WHLichSpear.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSequence.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "WH/Monster/Boss/Lich/PhaseTwo/WHLichLifeVessel.h"
#include "WH/Monster/Boss/Lich/PhaseTwo/WHLichVesselSites.h"
#include "Components/StaticMeshComponent.h"
#include "WH/Monster/Boss/Lich/Movement/WHLichFacing.h"
#include "WH/Monster/Boss/Lich/Skills/WHLichDeadWave.h"
#include "WH/Monster/Boss/Lich/Skills/WHLichBlinkVeil.h"
#include "WH/AbilitySystem/Attribute/WHCharacterAttributeSet.h"
#include "WH/Monster/Boss/Shared/WHChampionArena.h"
#include "Components/BoxComponent.h"
#include "Components/MeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

#include "WH/Monster/Boss/Lich/Skills/WHLichOrb.h"
#include "WH/Monster/Boss/Lich/Movement/WHLichPhaseOneWalk.h"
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
        if (!Hit.GetComponent() || Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block ||
            Hit.ImpactPoint.Z > Center.Z + Character->GetCharacterMovement()->MaxStepHeight ||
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
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick = true;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Violet(TEXT("/Game/WH/Monster/VFX/Lich/LifeVessel/M_LichVesselShield"));
    static ConstructorHelpers::FObjectFinder<USkeletalMesh> Reaper(TEXT("/Game/WH/Monster/Mesh/Lich/AbyssalReaper/SK_AbyssalReaper"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Idle(TEXT("/Game/WH/Monster/Mesh/Lich/AbyssalReaper/A_ReaperIdle"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Slash(TEXT("/Game/WH/Monster/Mesh/Lich/AbyssalReaper/A_ReaperOrbitSlash"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Return(TEXT("/Game/WH/Monster/Mesh/Lich/AbyssalReaper/A_ReaperRangedFanCombo"));
    RisingCut = Return.Object;
    static ConstructorHelpers::FObjectFinder<UAnimSequence> CloseSlashAsset(TEXT("/Game/WH/Monster/Mesh/Lich/AbyssalReaper/A_ReaperAirFollowCombo"));
    CloseSlash = CloseSlashAsset.Object;
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Vertical(TEXT("/Game/WH/Monster/Mesh/Lich/AbyssalReaper/A_Reaper_Falling_Vertical_V5"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Land(TEXT("/Game/WH/Monster/Mesh/Lich/AbyssalReaper/A_Reaper_Falling_V5_To_Idle"));
    FallingSlash = Vertical.Object;
    FallingRecovery = Land.Object;
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Charge(TEXT("/Game/WH/Monster/Mesh/Lich/AbyssalReaper/A_Reaper_ChargedSlash_Combat"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Recover(TEXT("/Game/WH/Monster/Mesh/Lich/AbyssalReaper/A_Reaper_HorizontalSlash_Charge02_ToIdle"));
    ChargeSlash = Charge.Object;
    ChargeRecovery = Recover.Object;
    SweepAnimation = Slash.Object;
    ReaperMesh = Reaper.Object;
    ReaperIdle = Idle.Object;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> RestMaterial(TEXT("/Game/WH/Monster/Materials/Dissolve/Lich/M_AbyssalReaper_Dissolve"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mote(TEXT("/Game/WH/Monster/VFX/Lich/RainFinale/M_DuelHotEmber"));
    FinalBodyMaterial = RestMaterial.Object;
    MoteMaterial = Mote.Object;
    ShieldMesh = Sphere.Object;
    ShieldMaterial = Violet.Object;
}

void UWHLichCombatAI::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    if (!LifeVessels.IsEmpty() && CastChecked<AWHMonsterCharacterBase>(GetOwner())->IsDead())
        ClearLifeVessels();
    if (bReaperForm && !bSpentLastStand && !IsChangingPhase() && TryEmergencyLastStand()) return;
    if (SweepStart >= 0.) { UpdateSweep(); return; }
    if (UpdateBlink(GetWorld()->GetTimeSeconds())) return;
    if (bVesselRitual)
    {
        UpdateVesselRitual(DeltaTime);
        return;
    }
    auto* Boss = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Boss || Boss->IsDead() || !Spells || !Spells->CanBeginPhaseBlink()
        || (ActiveSkill && ActiveSkill->IsSkillRunning())) return;
    if (bReaperForm && !bSpentLastStand && !IsChangingPhase() && TryLeavePlayerHead(*Boss)) return;
    if (!Target.IsValid() || (!bReaperForm && !Spells->CanChooseSpell())) return;

    const FVector Offset = Target->GetActorLocation() - Boss->GetActorLocation();
    const FVector Direction = Offset.GetSafeNormal2D();
    if (Direction.IsNearlyZero()) return;
    FRotator Rotation = Boss->GetActorRotation();
    const float Error = FMath::FindDeltaAngleDegrees(WHLichFacing::Forward(*Boss).Rotation().Yaw, Direction.Rotation().Yaw);
    const float MaxStep = FMath::Max(1.f, FacingTurnRate) * DeltaTime;
    // Track lateral motion while retaining the eased turn for a stationary target.
    const FVector RelativeVelocity = Target->GetVelocity() - Boss->GetVelocity();
    const float TargetYawRate = FMath::RadiansToDegrees(
        FVector::CrossProduct(Direction, RelativeVelocity).Z / FMath::Max(Offset.Size2D(), 1.0));
    const float TrackingStep = TargetYawRate * DeltaTime;
    const float EasedStep = Error * (1.f - FMath::Exp(-7.f * DeltaTime));
    const float Step = FMath::Clamp(EasedStep + TrackingStep, FMath::Min(Error, 0.f), FMath::Max(Error, 0.f));
    Rotation.Yaw += FMath::Clamp(Step, -MaxStep, MaxStep);
    GetOwner()->SetActorRotation(Rotation);
    if (bReaperForm && bRecoveryFlight && !bSpentLastStand && !IsChangingPhase())
        UpdateRecoveryFlight(*Boss, Direction, Offset.Size2D(), DeltaTime);
}

void UWHLichCombatAI::UpdateRecoveryFlight(ACharacter& Boss, const FVector& Direction, float Distance, float DeltaTime)
{
    if (!CombatArena || !CombatArena->Bounds) return;
    const FVector Side = FVector::CrossProduct(FVector::UpVector,Direction);
    const float Radial = FMath::Clamp((Distance - 430.f) / 200.f, -1.f, 1.f);
    for (int32 Attempt=0; Attempt<2; ++Attempt)
    {
        const FVector Drift = (Side * RecoverySide + Direction * Radial).GetSafeNormal2D();
        const FVector Step = Drift * (145.f * DeltaTime);
        if (CombatArena->ContainsLocation(Boss.GetActorLocation()+Drift*(Boss.GetSimpleCollisionRadius()+55.f)) && HasStepSpace(Drift))
        {
            FHitResult Hit;
            Boss.AddActorWorldOffset(Step,true,&Hit);
            if (!Hit.bBlockingHit) return;
        }
        RecoverySide *= -1.f;
    }
}

bool UWHLichCombatAI::TryLeavePlayerHead(ACharacter& Boss)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now<NextPerchCheck || !CombatArena || !CombatArena->Bounds) return false;
    const FVector Origin=Boss.GetActorLocation();
    const float Half=Boss.GetSimpleCollisionHalfHeight(), Radius=Boss.GetSimpleCollisionRadius();
    APawn* Support=nullptr;
    TArray<APawn*,TInlineAllocator<4>> Occupants;
    for (auto It=GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        APawn* Player=It->Get() ? It->Get()->GetPawn() : nullptr;
        if (!IsValid(Player)) continue;
        Occupants.Add(Player);
        const FVector Position=Player->GetActorLocation();
        const double Gap=Origin.Z-Half-Position.Z-Player->GetSimpleCollisionHalfHeight();
        if ((Boss.GetMovementBase() && Boss.GetMovementBase()->GetOwner()==Player)
            || (Gap>=-24. && Gap<=15. && FVector::Dist2D(Origin,Position)<Player->GetSimpleCollisionRadius()+Radius*.4f))
            Support=Player;
    }
    if (!Support) return false;
    const auto* Box=CombatArena->Bounds.Get();
    const FVector Extent=Box->GetScaledBoxExtent();
    const double Margin=Radius+25.;
    if (Extent.X<=Margin || Extent.Y<=Margin) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ReaperPerchBlink),false,&Boss);
    Query.AddIgnoredActor(CombatArena.Get());
    FCollisionQueryParams Sight=Query;
    Sight.AddIgnoredActor(Support);
    for (int32 I=0; I<24; ++I)
    {
        const FVector Local(FMath::FRandRange(Margin-Extent.X,Extent.X-Margin),FMath::FRandRange(Margin-Extent.Y,Extent.Y-Margin),0.);
        FVector Spot=Box->GetComponentLocation()+Box->GetComponentQuat().RotateVector(Local);
        if (Occupants.ContainsByPredicate([&](APawn* Pawn){return FVector::DistSquared2D(Spot,Pawn->GetActorLocation())<FMath::Square(300.+Radius);})) continue;
        FHitResult Floor;
        Spot.Z=Support->GetActorLocation().Z;
        if (!GetWorld()->LineTraceSingleByChannel(Floor,Spot+FVector::UpVector*100.,Spot-FVector::UpVector*450.,ECC_Visibility,Query)
            || Cast<APawn>(Floor.GetActor()) || !Boss.GetCharacterMovement()->IsWalkable(Floor)) continue;
        Spot.Z=Floor.ImpactPoint.Z+Half+PostVesselHoverHeight;
        if (!CombatArena->ContainsLocation(Spot) ||
            GetWorld()->OverlapBlockingTestByProfile(Spot,FQuat::Identity,Boss.GetCapsuleComponent()->GetCollisionProfileName(),Boss.GetCapsuleComponent()->GetCollisionShape(),Query)
            || GetWorld()->LineTraceTestByChannel(Spot,Support->GetActorLocation(),ECC_Visibility,Sight)) continue;
        if (!Boss.TeleportTo(Spot,Boss.GetActorRotation(),false,true)) continue;
        Boss.SetBase(nullptr);
        Boss.GetCharacterMovement()->StopMovementImmediately();
        Boss.GetCharacterMovement()->SetMovementMode(MOVE_Flying);
        ShowBlinkVeil(Origin,false);
        ShowBlinkVeil(Spot,true);
        Boss.ForceNetUpdate();
        NextPerchCheck=Now+.6;
        return true;
    }
    NextPerchCheck=Now+.5;
    return false;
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
    if (SweepStart >= 0.) EndSweep();
    Target.Reset();
}

bool UWHLichCombatAI::TryBeginMarshWave(UWHLichDeadWave& Wave)
{
    if (SweepStart>=0. || IsChangingPhase() || (ActiveSkill && ActiveSkill->IsSkillRunning()))
        return false;
    if (Walk) Walk->RequestWalkVelocity(FVector::ZeroVector);
    if (auto* Controller=Cast<AAIController>(CastChecked<ACharacter>(GetOwner())->GetController()))
        Controller->StopMovement();
    CastChecked<ACharacter>(GetOwner())->GetCharacterMovement()->StopMovementImmediately();
    ActiveSkill=&Wave;
    return true;
}

bool UWHLichCombatAI::TryEmergencyLastStand()
{
    auto* Boss = Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Boss || Boss->IsDead() || !Spells || !IsValid(CombatArena)) return false;
    const auto* Stats = Boss->GetAbilitySystemComponent()->GetSet<UWHCharacterAttributeSet>();
    if (!Stats || Stats->GetHealth() <= 0.f || Stats->GetHealth() > LastStandFloor(Stats->GetMaxHealth()) + KINDA_SMALL_NUMBER)
        return false;
    FVector Floor;
    if (!GetArenaGroundCenter(Floor)) return false;
    const auto Dead = FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"));
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        APawn* Player = It->Get() ? It->Get()->GetPawn() : nullptr;
        const auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Player);
        if (!IsValid(Player) || !ASC || ASC->HasMatchingGameplayTag(Dead) || !CombatArena->ContainsLocation(Player->GetActorLocation())) continue;
        StopCombat();
        Spells->CancelForPhaseChange();
        if (Spells->IsHeavyStaggerActive()) Spells->SetHeavyStagger(false, 0.f);
        if (!Spells->StartLastStand(Player, Floor, true)) return false;
        if (auto* Controller = Cast<AAIController>(Boss->GetController())) Controller->StopMovement();
        UWHMonsterAudioComponent::Emit(Boss, TEXT("LastStandStart"), Boss->GetActorLocation());
        return true;
    }
    return false;
}

float UWHLichCombatAI::LastStandFloor(float MaxHealth) const
{
    return bReaperForm && IsValid(CombatArena) && !bFinalDefeat ? MaxHealth * .01f : 0.f;
}

void UWHLichCombatAI::OnDamagedByField()
{
    if (!bReaperForm || bSpentLastStand || bFinalDefeat || IsChangingPhase()) return;
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - LastFieldHit < .5) return;
    LastFieldHit = Now;
    const double Before = FMath::Max(0., NextRearBlink - Now);
    NextRearBlink = FMath::Max(Now, NextRearBlink - FieldBlinkReduction);
    UE_LOG(LogTemp, Verbose, TEXT("Lich field hit: rear blink remaining %.2f -> %.2f"), Before, NextRearBlink - Now);
}

bool UWHLichCombatAI::Plan()
{
    if (bSpentLastStand || bFinalDefeat) return false;
    bRecoveryFlight=false;
    if (IsChangingPhase() || SweepStart >= 0.) return false;
    auto* Boss=Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Boss || Boss->IsDead() || !Spells || Spells->IsHeavyStaggerActive())
    {
        StopCombat();
        return false;
    }
    const double Now=GetWorld()->GetTimeSeconds();
    if (ActiveSkill)
    {
        if (ActiveSkill->IsSkillRunning()) return false;
        // The transformed wave already includes its full stationary recovery.
        ExtraRecovery=Now+(bReaperForm && ActiveSkill->IsA<UWHLichDeadWave>() ? 0.f : Spells->Cooldown);
        ActiveSkill=nullptr;
    }
    if (bReaperForm && !bSpentLastStand && Spells->CanBeginPhaseBlink() && TryLeavePlayerHead(*Boss))
        return false;
    // Readiness gates the next decision, not the lifetime of an action in progress.
    if (!Spells->CanChooseSpell())
    {
        if (bReaperForm)
        {
            bRecoveryFlight=Spells->CanBeginPhaseBlink();
            if (Walk) Walk->RequestWalkVelocity(FVector::ZeroVector);
        }
        else StopCombat();
        return false;
    }
    if (Now<ExtraRecovery) { bRecoveryFlight=bReaperForm; return false; }

    TArray<APawn*,TInlineAllocator<4>> Players;
    const float Detection=FMath::Max(NoticeRange,Spells->CastRange);
    auto* MarshWave=bReaperForm ? Boss->FindComponentByClass<UWHLichDeadWave>() : nullptr;
    const auto InChargeArea=[this](const FVector& Point)
    {
        if (!CombatArena || !CombatArena->Bounds) return true;
        const auto* Box=CombatArena->Bounds.Get();
        const FVector Local=Box->GetComponentTransform().InverseTransformPosition(Point);
        const FVector Extent=Box->GetUnscaledBoxExtent();
        return FMath::Abs(Local.X)<=Extent.X && FMath::Abs(Local.Y)<=Extent.Y;
    };
    const auto Dead=FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"));
    for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
    {
        APawn* Pawn=It->Get() ? It->Get()->GetPawn() : nullptr;
        auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);
        if (IsValid(Pawn) && ASC && !ASC->HasMatchingGameplayTag(Dead)
            && (FVector::DistSquared2D(Pawn->GetActorLocation(),Boss->GetActorLocation())<=FMath::Square(Detection)
                || (bReaperForm && InChargeArea(Pawn->GetActorLocation())
                    && ((Now>=NextCharge && FVector::DistSquared2D(Pawn->GetActorLocation(),Boss->GetActorLocation())<=FMath::Square(ChargeRange))
                        || (MarshWave && MarshWave->IsActive() && FVector::DistSquared2D(Pawn->GetActorLocation(),Boss->GetActorLocation())<=FMath::Square(MarshWave->MarshCastRange)
                            && MarshWave->CanPlanFor(Pawn))))))
            Players.Add(Pawn);
    }

    if (bReaperForm && !bSpentLastStand && CombatArena)
    {
        const auto* ASC = Boss->GetAbilitySystemComponent();
        const auto* Stats = ASC ? ASC->GetSet<UWHCharacterAttributeSet>() : nullptr;
        FVector Floor;
        if (Stats && Stats->GetHealth() > 0.f && Stats->GetHealth() <= Stats->GetMaxHealth()*LastStandHealthRatio
            && GetArenaGroundCenter(Floor))
        {
            for (APawn* Player : Players)
            {
                if (!CombatArena->ContainsLocation(Player->GetActorLocation())) continue;
                if (!Spells->StartLastStand(Player, Floor)) break;
                UWHMonsterAudioComponent::Emit(GetOwner(), TEXT("LastStandStart"), GetOwner()->GetActorLocation());
                // StartLastStand already committed this decision. The BT execute task must not replay the previous attack.
                Target.Reset();
                if (Walk) Walk->RequestWalkVelocity(FVector::ZeroVector);
                if (auto* Controller = Cast<AAIController>(Boss->GetController())) Controller->StopMovement();
                return true;
            }
        }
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
        FVector RearSpot;
        const bool bFieldPressure = Now - LastFieldHit <= 2.;
        if (bReaperForm && CloseSlash && Now>=NextRearBlink && Distance<=RearBlinkRange &&
            (bFieldPressure || Distance>RisingCutRange) && FindRearSpot(*Pawn,RearSpot))
            Edges.Add({{EAction::RearBlinkSlash},RearBlinkRange,false,false,bFieldPressure ? 0.f : .07f});
        if (bReaperForm && ChargeSlash && ChargeRecovery && Now >= NextCharge && Distance <= ChargeRange)
            Edges.Add({{EAction::ChargedSlash},ChargeRange,false,false,.08f});
        if (bReaperForm && SweepAnimation && Now >= NextSweep && Distance <= 1100.f)
            Edges.Add({{EAction::ReaperSweep},1100.f,false,false,.06f});
        if (CanRain) Edges.Add({{EAction::Rain},Rain->CastRange,false,!bReaperForm,bReaperForm ? .05f : .8f});
        if (!bReaperForm) Edges.Add({{EAction::Orb},Spells->CastRange,false,false,2.f});
        for (UWHLichPlannedSkill* Skill:Skills)
            if (IsValid(Skill) && Skill->IsActive() && Skill->CanPlanFor(Pawn))
            {
                const float CastDistance=Skill==MarshWave ? MarshWave->MarshCastRange : Skill->Range;
                Edges.Add({{EAction::Extra,Skill},CastDistance,Skill->bNeedsGrip,false,FMath::Max(.1f,Skill->Cost)});
            }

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
                // In solo combat, covering the target with rain is an attack goal on its own.
                After.Fired=!Edge.ProducesGrip || Players.Num()==1;
                Self(Self,After,Depth+1,Cost+Edge.Cost,Depth ? First : Edge.Step);
            }
        };
        Search(Search,{Distance,Gripped,false},0,0.f,{EAction::Approach});
    }
    if (bReaperForm && !Target.IsValid() && !Players.IsEmpty())
    {
        for (APawn* Player : Players)
            if (!Target.IsValid() || Boss->GetSquaredDistanceTo(Player)<Boss->GetSquaredDistanceTo(Target.Get())) Target=Player;
        bRecoveryFlight=true;
    }
    if (auto* Controller=Cast<AAIController>(Boss->GetController()))
        if (auto* Blackboard=Controller->GetBlackboardComponent())
            Blackboard->SetValueAsObject(TEXT("TargetActor"),Target.Get());
    if (!Target.IsValid()) {StopCombat();return false;}
    return !bRecoveryFlight;
}
void UWHLichCombatAI::Execute()
{
    if (bSpentLastStand || bFinalDefeat) return;
    APawn* Pawn=Target.Get();
    if (!Pawn || !Spells || (ActiveSkill && ActiveSkill->IsSkillRunning())) return;
    const double Now=GetWorld()->GetTimeSeconds();
    const FVector Direction=(Pawn->GetActorLocation()-GetOwner()->GetActorLocation()).GetSafeNormal2D();
    if (NextStep.Action==EAction::Approach)
    {
        if (Walk) Walk->RequestWalkVelocity(HasStepSpace(Direction) ? Direction*ApproachSpeed : FVector::ZeroVector);
        return;
    }
    if (Walk) Walk->RequestWalkVelocity(FVector::ZeroVector);
    if (NextStep.Action==EAction::RearBlinkSlash) { BeginRearSlash(*Pawn); return; }
    if (NextStep.Action==EAction::ChargedSlash) { BeginChargedSlash(*Pawn); return; }
    if (NextStep.Action == EAction::ReaperSweep)
    {
        if (BeginSweep(*Pawn))
            UWHMonsterAudioComponent::Emit(GetOwner(), TEXT("ReaperSweep"), GetOwner()->GetActorLocation());
        return;
    }
    if (FMath::Abs(FMath::FindDeltaAngleDegrees(WHLichFacing::Forward(*GetOwner()).Rotation().Yaw,Direction.Rotation().Yaw))>12.f) return;
    FName Voice;
    const bool bEmpowered = UsesEmpoweredOrb();
    if (NextStep.Action == EAction::Rain && Spells->TryCastRain(Pawn, Now))
    {
        bLastWasOrb = false;
        Voice = bReaperForm ? TEXT("ReaperRain") : bEmpowered ? TEXT("EmpoweredRain") : TEXT("RainCast");
    }
    else if (NextStep.Action == EAction::Orb && Spells->CastAt(Pawn))
    {
        bLastWasOrb = true;
        Voice = bEmpowered ? TEXT("EmpoweredOrb") : TEXT("OrbCast");
    }
    else if (NextStep.Action == EAction::Extra && NextStep.Skill && NextStep.Skill->StartSkill(Pawn))
    {
        ActiveSkill = NextStep.Skill;
        if (ActiveSkill->IsA<UWHLichSpearRack>())
            Voice = bReaperForm ? TEXT("WingBarrage") : bEmpowered ? TEXT("SpearRain") : TEXT("SpearSummon");
        else if (ActiveSkill->IsA<UWHLichDeadWave>())
            Voice = bReaperForm ? TEXT("ReaperWave") : TEXT("WaveCast");
        else if (ActiveSkill->IsA<UWHLichRoyalSeal>())
            Voice = bEmpowered ? TEXT("EmpoweredSeal") : TEXT("SealCast");
        else if (ActiveSkill->IsA<UWHLichScythe>() && !bReaperForm)
            Voice = bEmpowered ? TEXT("EmpoweredScythe") : TEXT("ScytheCast");
        else if (ActiveSkill->IsA<UWHLichFingerFlick>() || ActiveSkill->IsA<UWHLichHoverRetreat>())
            Voice = bEmpowered ? TEXT("EscapeBlink") : TEXT("CloseRange");
    }
    if (!Voice.IsNone())
        UWHMonsterAudioComponent::Emit(GetOwner(), Voice, GetOwner()->GetActorLocation());
}

bool UWHLichCombatAI::HasStepSpace(const FVector& Direction) const
{
    const auto* Character=CastChecked<ACharacter>(GetOwner());
    const FVector Feet=Character->GetActorLocation()-FVector(0,0,Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    const FVector Ahead=Feet+Direction*55.f;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(LichFootwork),false,Character);
    Q.AddIgnoredActor(Target.Get());
    return !GetWorld()->SweepTestByChannel(Feet+FVector(0,0,70),Ahead+FVector(0,0,70),FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(24.f),Q)
        && GetWorld()->LineTraceTestByChannel(Ahead+FVector(0,0,40),Ahead-FVector(0,0,55 + (Character->GetCharacterMovement()->IsFlying() ? VesselHoverHeight : 0.f)),ECC_Visibility,Q);
}

void UWHLichCombatAI::ShowBlinkVeil_Implementation(FVector_NetQuantize10 Location,bool bArrival)
{
    if (GetNetMode()==NM_DedicatedServer) return;
    // Share the visual facing plane across the body and its staff.
    const FVector Facing=WHLichFacing::Forward(*GetOwner());
    const float Stamp=(GetWorld()->GetTimeSeconds()+1.f)*(bArrival?-1.f:1.f);
    TInlineComponentArray<UMeshComponent*> Parts(GetOwner());
    double Reach=1.;
    for (const auto* Part : Parts)
    {
        if (!Part->IsVisible()) continue;
        const FVector Delta=Part->Bounds.Origin-GetOwner()->GetActorLocation();
        Reach=FMath::Max(Reach,FMath::Abs(Delta|Facing)+(Part->Bounds.BoxExtent|Facing.GetAbs()));
    }
    for (auto* Part : Parts)
    {
        Part->SetCustomPrimitiveDataVector3(12,Facing);
        Part->SetCustomPrimitiveDataFloat(16,Stamp);
        Part->SetCustomPrimitiveDataFloat(17,Reach);
    }
    if (auto* Veil=GetWorld()->SpawnActor<AWHLichBlinkVeil>(Location,FRotator::ZeroRotator))
        Veil->Start(bArrival);
}

bool UWHLichCombatAI::FindEscapeDestination(const APawn& Threat, float Distance, FVector& Destination) const
{
    const auto* Boss = Cast<ACharacter>(GetOwner());
    if (!Boss || !CombatArena || !CombatArena->Bounds || Distance <= 0.f) return false;
    const auto* Bounds = CombatArena->Bounds.Get();
    const auto* Capsule = Boss->GetCapsuleComponent();
    const FVector Origin = Boss->GetActorLocation();
    FVector Away = (Origin - Threat.GetActorLocation()).GetSafeNormal2D();
    if (Away.IsNearlyZero()) Away = -WHLichFacing::Forward(*Boss).GetSafeNormal2D();
    const FVector Extent = Bounds->GetScaledBoxExtent();
    const float Radius = Capsule->GetScaledCapsuleRadius();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(LichEscapeBlink), false, Boss);
    Query.AddIgnoredActor(CombatArena);
    for (const float Scale : {1.f, .6f})
    {
        for (const float Yaw : {0.f, 45.f, -45.f, 90.f, -90.f})
        {
            FVector Spot = Origin + Away.RotateAngleAxis(Yaw, FVector::UpVector) * Distance * Scale;
            const FVector Local = Bounds->GetComponentQuat().UnrotateVector(Spot - Bounds->GetComponentLocation());
            if (FMath::Abs(Local.X) + Radius > Extent.X || FMath::Abs(Local.Y) + Radius > Extent.Y) continue;
            FHitResult Floor;
            if (!GetWorld()->LineTraceSingleByChannel(Floor, Spot, Spot - FVector::UpVector *
                (Capsule->GetScaledCapsuleHalfHeight() + PostVesselHoverHeight + 200.f), ECC_Visibility, Query)
                || !Boss->GetCharacterMovement()->IsWalkable(Floor) || Cast<APawn>(Floor.GetActor())) continue;
            Spot.Z = Floor.ImpactPoint.Z + Capsule->GetScaledCapsuleHalfHeight() + PostVesselHoverHeight;
            if (GetWorld()->SweepTestByProfile(Origin, Spot, FQuat::Identity, Capsule->GetCollisionProfileName(),
                Capsule->GetCollisionShape(), Query)) continue;
            Destination = Spot;
            return true;
        }
    }
    return false;
}

void UWHLichCombatAI::SpawnLifeVessels(const FVector& Center)
{
    if (!LifeVesselClass || !CombatArena || !CombatArena->Bounds) return;
    const auto* Box = CombatArena->Bounds.Get();
    const FVector Extent = Box->GetScaledBoxExtent();
    const double Half = FMath::Clamp<double>(VesselSquareSide * .5, 0., FMath::Max(0., FMath::Min(Extent.X, Extent.Y) - 50.));
    auto* Room = CombatArena->GetParentActor();
    auto* SiteGroup = Room ? Room->FindComponentByClass<UWHLichVesselSites>() : nullptr;
    TArray<UStaticMeshComponent*> Sites;
    if (SiteGroup) SiteGroup->GetSites(Sites);
    const bool bPlaced = Sites.Num() == 4;
    if (!bPlaced && Half < 50.) return;
    const FRotator Facing(0., Box->GetComponentRotation().Yaw, 0.);
    FActorSpawnParameters Params;
    Params.Owner = GetOwner();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Params.bDeferConstruction = true;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(LichVesselGround), false, GetOwner());
    Query.AddIgnoredActor(CombatArena);
    for (const auto* Site : Sites) Query.AddIgnoredComponent(Site);
    for (int32 I = 0; I < 4; ++I)
    {
            FVector Spot = bPlaced ? Sites[I]->Bounds.Origin :
                Center + Facing.RotateVector(FVector(I < 2 ? -Half : Half, I % 2 ? Half : -Half, 0.));
            USceneComponent* GroundAnchor = nullptr;
            if (bPlaced)
            {
                for (USceneComponent* Child : Sites[I]->GetAttachChildren())
                    if (Child && Child->ComponentHasTag(TEXT("LifeVesselGround")))
                    {
                        GroundAnchor = Child;
                        break;
                    }
            }
            FHitResult Hit;
            if (GroundAnchor)
                Spot = GroundAnchor->GetComponentLocation();
            else if (GetWorld()->LineTraceSingleByObjectType(Hit, Spot + FVector::UpVector * 150.,
                Spot - FVector::UpVector * 300., FCollisionObjectQueryParams(ECC_WorldStatic), Query))
                Spot.Z = Hit.ImpactPoint.Z;
            if (auto* Vessel = GetWorld()->SpawnActor<AWHLichLifeVessel>(LifeVesselClass, Spot, Facing, Params))
            {
                if (bFinalRitualAttempted) Vessel->UseFinalRitualColors();
                Vessel->FinishSpawning(Vessel->GetActorTransform(), true);
                if (bPlaced)
                {
                    SiteGroup->BreakSite(I);
                    Vessel->BeginEmergence();
                }
                LifeVessels.Add(Vessel);
                Vessel->OnBroken.AddDynamic(this, &ThisClass::OnVesselBroken);
            }
    }
}

void UWHLichCombatAI::ChangeVesselHealthPercent(float Percent)
{
    auto* Boss = CastChecked<AWHMonsterCharacterBase>(GetOwner());
    auto* ASC = Boss->GetAbilitySystemComponent();
    if (!ASC || Boss->IsDead()) return;
    const auto Health = UWHCharacterAttributeSet::GetHealthAttribute();
    const float Current = ASC->GetNumericAttribute(Health);
    const float Maximum = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute());
    if (Current <= 0.f || Maximum <= 0.f) return;
    const float Delta = FMath::Clamp(Maximum * Percent * .01f, -Current, FMath::Max(0.f, Maximum - Current));
    if (!FMath::IsNearlyZero(Delta))
    {
        ASC->ApplyModToAttribute(Health, EGameplayModOp::Additive, Delta);
        Boss->ForceNetUpdate();
    }
}

void UWHLichCombatAI::BeginReaperTransformation()
{
    if (!GetOwner()->HasAuthority() || CocoonStart != 0. || bReaperForm) return;
    CocoonStart = GetWorld()->GetTimeSeconds();
    for (const auto& Vessel : LifeVessels)
    {
        if (!Vessel.IsValid()) continue;
        Vessel->OnBroken.RemoveDynamic(this, &ThisClass::OnVesselBroken);
        Vessel->BeginPedestalSink();
    }
    LifeVessels.Reset();
    SetVesselShield(false);
    if (auto* State = GetWorld()->GetGameState<AWHGameState>())
        State->SetMusicState(EWHMusicStateType::BossTransformIntro);
    OnRep_CocoonStart();
    GetOwner()->ForceNetUpdate();
}

void UWHLichCombatAI::OnVesselBroken(AWHBreakableProp* Vessel)
{
    Vessel->OnBroken.RemoveDynamic(this, &ThisClass::OnVesselBroken);
    const bool bLastVessel = !LifeVessels.ContainsByPredicate([](const auto& V){ return V.IsValid() && !V->bBroken; });
    if (bLastVessel)
    {
        SetVesselShield(false);
        for (const auto& Remaining : LifeVessels)
            if (Remaining.IsValid()) Remaining->BeginPedestalSink();
    }
    const float Loss = bFinalRitualAttempted ? ThirdPhaseBreakPercent : VesselBreakPercent;
    ChangeVesselHealthPercent(-FMath::Max(0.f, Loss));
    if (bLastVessel && bFinalRitualAttempted)
    {
        const auto* Boss = CastChecked<AWHMonsterCharacterBase>(GetOwner());
        if (const auto* ASC = Boss->GetAbilitySystemComponent())
        {
            const float Health = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute());
            const float Maximum = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute());
            if (!Boss->IsDead() && Maximum > 0.f && Health >= Maximum * .5f)
            {
                BeginReaperTransformation();
            }
            else if (auto* State = GetWorld()->GetGameState<AWHGameState>())
            {
                if (State->GetMusicState() == EWHMusicStateType::BossVesselPrelude ||
                    State->GetMusicState() == EWHMusicStateType::BossVesselChoir)
                    State->SetMusicState(PreVesselMusic);
            }
        }
    }
}

void UWHLichCombatAI::UpdateVesselRitual(float DeltaTime)
{
    int32 Alive = 0;
    for (const auto& Vessel : LifeVessels)
    {
        if (!Vessel.IsValid() || Vessel->bBroken) continue;
        // GAS finishes a lethal vessel hit on the following tick. Apply its HP loss first.
        if (Vessel->CurrentHealth <= 0.f) return;
        ++Alive;
    }
    if (Alive && bFinalRitualAttempted && VesselChoirAt > 0. && GetWorld()->GetTimeSeconds() >= VesselChoirAt)
    {
        VesselChoirAt = 0.;
        if (auto* State = GetWorld()->GetGameState<AWHGameState>())
            if (State->GetMusicState() == EWHMusicStateType::BossVesselPrelude)
                State->SetMusicState(EWHMusicStateType::BossVesselChoir);
    }
    if (Alive == 0)
    {
        SetVesselShield(false);
        if (CocoonStart != 0.)
        {
            const double Age = GetWorld()->GetTimeSeconds() - CocoonStart;
            if (Age >= AWHLichCocoon::RevealTime && !bReaperForm)
            {
                CombatPhase = ECombatPhase::Three;
                bReaperForm = true;
                // Keep the opening vocal phrase intact while combat resumes.
                if (auto* State = GetWorld()->GetGameState<AWHGameState>())
                {
                    constexpr float VerseEnd = 11.06f; // Opening cue starts at 9.80 in the original track.
                    FTimerHandle MusicTransition;
                    GetWorld()->GetTimerManager().SetTimer(MusicTransition,
                        FTimerDelegate::CreateWeakLambda(this, [this, WeakState = TWeakObjectPtr<AWHGameState>(State)]()
                        {
                            auto* Boss = Cast<AWHMonsterCharacterBase>(GetOwner());
                            if (WeakState.IsValid() && Boss && !Boss->IsDead() &&
                                WeakState->GetMusicState() == EWHMusicStateType::BossTransformIntro)
                                WeakState->SetMusicState(EWHMusicStateType::BossTransformed);
                        }), VerseEnd - AWHLichCocoon::RevealTime, false);
                }
                OnRep_ReaperForm();
                GetOwner()->ForceNetUpdate();
            }
            if (Age < AWHLichCocoon::Duration) return;
        }
        FVector Position = GetOwner()->GetActorLocation();
        if (DescentProgress < 0.f)
        {
            DescentStartZ = Position.Z;
            DescentProgress = 0.f;
        }
        DescentProgress = FMath::Min(1.f, DescentProgress + DeltaTime / 1.2f);
        Position.Z = FMath::Lerp(DescentStartZ, HoverGroundCenterZ + PostVesselHoverHeight,
            FMath::SmoothStep(0.f, 1.f, DescentProgress));
        GetOwner()->SetActorLocation(Position, true);
        bVesselRitual = DescentProgress < 1.f;
        bPhaseChangePending=false;
        HealElapsed = 0.f;
        return;
    }
    if (RiseProgress < 1.f)
    {
        RiseProgress = FMath::Min(1.f, RiseProgress + DeltaTime / 1.2f);
        FVector Position = GetOwner()->GetActorLocation();
        Position.Z = HoverStartZ + FMath::SmoothStep(0.f, 1.f, RiseProgress) * VesselHoverHeight;
        GetOwner()->SetActorLocation(Position, true);
    }

    const bool bFixedHealing = bFinalRitualAttempted;
    const float Interval = FMath::Max(.1f, bFixedHealing ? ThirdPhaseHealInterval : VesselHealInterval);
    HealElapsed += DeltaTime;
    if (HealElapsed >= Interval)
    {
        const int32 Pulses = FMath::FloorToInt(HealElapsed / Interval);
        HealElapsed -= Pulses * Interval;
        const float HealPerPulse = bFixedHealing ? ThirdPhaseHealPercent : VesselHealPercent * Alive;
        ChangeVesselHealthPercent(FMath::Max(0.f, HealPerPulse) * Pulses);
        if (bFinalRitualAttempted)
        {
            const auto* Boss = CastChecked<AWHMonsterCharacterBase>(GetOwner());
            const auto* ASC = Boss->GetAbilitySystemComponent();
            if (ASC && !Boss->IsDead())
            {
                const float Max = ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute());
                if (Max > 0.f && ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute()) >= Max)
                    BeginReaperTransformation();
            }
        }
    }
}

void UWHLichCombatAI::ClearLifeVessels()
{
    for (const auto& Vessel : LifeVessels)
        if (Vessel.IsValid() && !Vessel->IsPedestalSinking()) Vessel->Destroy();
    SetVesselShield(false);
    LifeVessels.Reset();
    bVesselRitual = false;
}

void UWHLichCombatAI::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (EndPlayReason == EEndPlayReason::Destroyed || EndPlayReason == EEndPlayReason::RemovedFromWorld)
        ClearLifeVessels();
    SetVesselShield(false);
    if (ShieldVisual) ShieldVisual->DestroyComponent();
    ShieldVisual = nullptr;
    Super::EndPlay(EndPlayReason);
}

bool UWHLichCombatAI::UpdateBlink(double Now)
{
    if (!IsValid(CombatArena)) { BlinkAt=-1.; bPhaseChangePending=false; return false; }
    if (bVesselRitual || bFinalRitualAttempted || Now<NextBlinkCheck) return false;
    auto* Boss=Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!Boss || Boss->IsDead()) { BlinkAt=-1.; bPhaseChangePending=false; return false; }
    if (BlinkAt<0.)
    {
        NextBlinkCheck=Now+.15;
        const float Threshold = CombatPhase == ECombatPhase::One ? BlinkHealthFraction : ThirdPhaseHealthFraction;
        if (Threshold<=0.f || !Spells) {bPhaseChangePending=false; return false;}
        const auto* ASC=Boss->GetAbilitySystemComponent();
        if (!ASC) return false;
        const float MaxHP=ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetMaxHealthAttribute());
        const float HP=ASC->GetNumericAttribute(UWHCharacterAttributeSet::GetHealthAttribute());
        FVector Ground;
        if (MaxHP<=0.f || HP<=0.f || HP>MaxHP*Threshold || !GetArenaGroundCenter(Ground))
        {
            bPhaseChangePending=false;
            return false;
        }
        if (!bPhaseChangePending)
        {
            bPhaseChangePending=true;
            // A travelling wave can remain active after the planner releases its cast pose.
            for (UWHLichPlannedSkill* Skill:Skills)
            {
                if (!IsValid(Skill)) continue;
                if (auto* Rack=Cast<UWHLichSpearRack>(Skill)) Rack->CancelForPhaseChange();
                else Skill->CancelSkill();
            }
            ActiveSkill=nullptr;
            Spells->CancelForPhaseChange();
        }
        if (!Spells->CanBeginPhaseBlink()) return false;
        if (Walk) Walk->RequestWalkVelocity(FVector::ZeroVector);
        BlinkAt=Now+.30;
        ShowBlinkVeil(Boss->GetActorLocation(),false);
    }
    if (Now<BlinkAt) return true;
    BlinkAt=-1.;
    NextBlinkCheck=Now+1.;
    FVector Floor;
    if (!GetArenaGroundCenter(Floor) || !Spells->CanBeginPhaseBlink()) return false;
    const FVector Center=Floor+FVector::UpVector*(Boss->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2.f);
    if (Boss->TeleportTo(Center,Boss->GetActorRotation(),false,false))
    {
        Boss->GetCharacterMovement()->StopMovementImmediately();
        Boss->ForceNetUpdate();
        if (CombatPhase == ECombatPhase::Two)
        {
            ClearLifeVessels();
            bFinalRitualAttempted = true;
        }
        else CombatPhase = ECombatPhase::Two;
        bPhaseChangePending=false;
        HealElapsed = 0.f;
        SpawnLifeVessels(Floor);
        if (!LifeVessels.IsEmpty())
        {
            if (bFinalRitualAttempted)
            {
                if (auto* State = GetWorld()->GetGameState<AWHGameState>())
                {
                    VesselChoirAt = GetWorld()->GetTimeSeconds() + 4.0;
                    PreVesselMusic = State->GetMusicState();
                    State->SetMusicState(EWHMusicStateType::BossVesselPrelude);
                }
            }
            bVesselRitual = true;
            SetVesselShield(true);
            HoverStartZ = Boss->GetActorLocation().Z;
            HoverGroundCenterZ = Floor.Z + Boss->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
            DescentProgress = -1.f;
            RiseProgress = 0.f;
            Boss->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
        }
        ExtraRecovery=Now+.52;
        ShowBlinkVeil(Boss->GetActorLocation(),true);
    }
    return true;
}
void UWHLichCombatAI::SetCombatArena(AWHChampionArena* Arena)
{
    if (GetOwner() && GetOwner()->HasAuthority()) CombatArena=Arena;
}
