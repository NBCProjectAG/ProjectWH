#include "WHChampionJumpSlamAbility.h"
#include "WHChampionObstacle.h"
#include "WH/Monster/Audio/WHMonsterAudioComponent.h"
#include "WH/Monster/Boss/Shared/WHBossFallingRock.h"
#include "WH/Monster/Boss/Champion/WHChampionCombatComponent.h"
#include "WH/Monster/Ability/WHMonsterMeleeAbility.h"
#include "WH/Monster/Boss/Shared/WHChampionArena.h"
#include "WHChampionStompWarning.h"
#include "WHChampionLandingShockwave.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Combat/WHCombatStatics.h"
#include "WH/Combat/WHDamageTypes.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayEffect.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Engine/ScopedMovementUpdate.h"
#include "TimerManager.h"

namespace
{
bool TraceJumpGeometry(UWorld& World, FHitResult& Hit, const FVector& Start, const FVector& End,
    FCollisionQueryParams Query)
{
    while (World.LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Query))
    {
        if (!WHChampionObstacle::IsProjectile(Hit) || !Hit.GetComponent()) return true;
        Query.AddIgnoredComponent(Hit.GetComponent());
    }
    return false;
}
}

UWHChampionJumpSlamAbility::UWHChampionJumpSlamAbility()
{
    InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
    const auto Attack = FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"));
    ActivationOwnedTags.AddTag(Attack); ActivationBlockedTags.AddTag(Attack);
    ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")));
    ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Staggered")));
}
FVector UWHChampionJumpSlamAbility::FlightPosition(const FVector& Start, const FVector& End, float Time,
    float Takeoff, float Apex, float Landing, float JumpHeight)
{
    const float Alpha = FMath::Clamp((Time - Takeoff) / FMath::Max(.01f, Landing - Takeoff), 0.f, 1.f);
    FVector Position = FMath::Lerp(Start, End, Alpha);
    const float Part = Time <= Apex ? FMath::Clamp((Time-Takeoff)/FMath::Max(.01f,Apex-Takeoff),0.f,1.f)
        : FMath::Clamp((Time-Apex)/FMath::Max(.01f,Landing-Apex),0.f,1.f);
    const float PeakZ = FMath::Max(Start.Z, End.Z) + FMath::Max(0.f, JumpHeight);
    Position.Z = Time <= Apex ? FMath::Lerp(Start.Z, PeakZ, 1.f-FMath::Square(1.f-Part))
        : FMath::Lerp(PeakZ, End.Z, FMath::Square(Part));
    return Position;
}
float UWHChampionJumpSlamAbility::FlightDuration(float Distance,float NearDistance,float ReferenceDistance,float FarDistance,
    float NearTime,float ReferenceTime,float FarTime)
{
    NearDistance=FMath::Max(0.f,NearDistance);FarDistance=FMath::Max(NearDistance+.02f,FarDistance);
    ReferenceDistance=FMath::Clamp(ReferenceDistance,NearDistance+.01f,FarDistance-.01f);
    const float Alpha=Distance<=ReferenceDistance
        ? FMath::Clamp((Distance-NearDistance)/(ReferenceDistance-NearDistance),0.f,1.f)
        : FMath::Clamp((Distance-ReferenceDistance)/(FarDistance-ReferenceDistance),0.f,1.f);
    return FMath::Max(.1f,Distance<=ReferenceDistance ? FMath::Lerp(NearTime,ReferenceTime,Alpha)
        : FMath::Lerp(ReferenceTime,FarTime,Alpha));
}
bool UWHChampionJumpSlamAbility::FindLandingGround(const FVector& Wanted, FVector& Ground) const
{
    auto* M = Monster.Get(); if (!M) return false;
    auto* S = M->FindComponentByClass<UWHChampionCombatComponent>();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ChampionJumpFloor), false, M);
    for (TActorIterator<ACharacter> It(GetWorld()); It; ++It) Query.AddIgnoredActor(*It);
    FHitResult Hit;
    if (!TraceJumpGeometry(*GetWorld(), Hit, Wanted + FVector(0,0,100), Wanted-FVector(0,0,600), Query)
        || !M->GetCharacterMovement()->IsWalkable(Hit)) return false;
    if (S && S->CombatArena && !S->CombatArena->ContainsLocation(Hit.ImpactPoint + FVector(0,0,10))) return false;
    Ground = Hit.ImpactPoint; return true;
}
void UWHChampionJumpSlamAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
    const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
    Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
    Monster = ActorInfo ? Cast<AWHMonsterCharacterBase>(ActorInfo->AvatarActor.Get()) : nullptr;
    auto* M = Monster.Get(); auto* S = M ? M->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
    auto* AI = M ? Cast<AAIController>(M->GetController()) : nullptr;
    Target = AI && AI->GetBlackboardComponent() ? Cast<AActor>(AI->GetBlackboardComponent()->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
    bLocked = bAirborne = bLanded = bSettingsSaved = false;
    bObstructedFall = bRootMotionSaved = false;
    AddedMovementIgnores.Reset();
    LandedAt=0.;
    ActiveMontage = S ? S->JumpSlamMontage.LoadSynchronous() : nullptr;
    if (!M || !M->HasAuthority() || M->IsDead() || !S || !S->bPhaseTwo || !S->bEnableJumpSlam
        || !Target.IsValid() || !ActiveMontage || !M->GetMesh()->GetAnimInstance()
        || !M->GetCharacterMovement()->IsMovingOnGround() || !S->JumpSlamDamageEffect.LoadSynchronous())
    { CancelJump(); return; }
    TakeoffTime=S->JumpSlamTakeoffTime; ApexTime=S->JumpSlamApexTime; LandingTime=S->JumpSlamLandingTime;
    PlayRate=FMath::Max(.1f,S->JumpSlamPlayRate); Height=FMath::Max(1.f,S->JumpSlamHeight); Radius=FMath::Max(1.f,S->JumpSlamRadius);
    if (TakeoffTime<0.f || ApexTime<=TakeoffTime || LandingTime<=ApexTime || LandingTime>=ActiveMontage->GetPlayLength()
        || !FindLandingGround(Target->GetActorLocation(),LandingPoint) || !CommitAbility(Handle,ActorInfo,ActivationInfo))
    { CancelJump(); return; }
    const float FlightSeconds=FlightDuration(FVector::Dist2D(M->GetActorLocation(),LandingPoint),
        S->JumpSlamMinDistance,S->JumpSlamReferenceDistance,S->JumpSlamMaxDistance,
        S->JumpSlamNearFlightTime,S->JumpSlamReferenceFlightTime,S->JumpSlamFarFlightTime);
    AirPlayRate=PlayRate*(LandingTime-TakeoffTime)/FlightSeconds;
    AI->StopMovement(); M->StopBlocking();
    auto* Move=M->GetCharacterMovement(); Move->StopMovementImmediately();
    bSavedControllerYaw=M->bUseControllerRotationYaw; bSavedDesiredRotation=Move->bUseControllerDesiredRotation;
    bSavedOrientMovement=Move->bOrientRotationToMovement; SavedMovementMode=Move->MovementMode; SavedCustomMode=Move->CustomMovementMode;
    bSettingsSaved=true; M->bUseControllerRotationYaw=false; Move->bUseControllerDesiredRotation=false; Move->bOrientRotationToMovement=false;
    // 궤적은 캡슐로 이동하므로 애니메이션 루트 이동을 중복 적용하지 않음
    auto* JumpAnim = M->GetMesh()->GetAnimInstance();
    SavedRootMotionMode = uint8(JumpAnim->RootMotionMode.GetValue());
    bRootMotionSaved = true;
    JumpAnim->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
    StartLocation=M->GetActorLocation();
    const FTransform Transform(FRotator(-90,0,0),LandingPoint+FVector(0,0,2));
    Warning=GetWorld()->SpawnActorDeferred<AWHChampionStompWarning>(AWHChampionStompWarning::StaticClass(),Transform,M,M,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (Warning)
    {
        Warning->SetReplicateMovement(true); Warning->InitializeWarning(Radius,(TakeoffTime+FlightSeconds)/PlayRate); Warning->FinishSpawning(Transform);
        Warning->SetNetUpdateFrequency(30.f);
    }
    auto* Task=UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this,NAME_None,ActiveMontage,PlayRate,NAME_None,true);
    if (!Task) { CancelJump(); return; }
    Task->OnCompleted.AddDynamic(this,&ThisClass::FinishJump); Task->OnInterrupted.AddDynamic(this,&ThisClass::CancelJump); Task->OnCancelled.AddDynamic(this,&ThisClass::CancelJump);
    GetWorld()->GetTimerManager().SetTimer(UpdateTimer,this,&ThisClass::UpdateJump,1.f/60.f,true);
    Task->ReadyForActivation();
}
void UWHChampionJumpSlamAbility::UpdateJump()
{
    auto* M=Monster.Get(); auto* S=M ? M->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
    if (!IsActive() || !M || M->IsDead() || !S) { CancelJump(); return; }
    auto* Anim=M->GetMesh()->GetAnimInstance();
    if (!Anim || !ActiveMontage) { CancelJump(); return; }
    // 별도 시간으로 판정하면 속도 변경 시 발과 피해 시점이 어긋나므로 실제 몽타주 위치를 기준으로 사용
    const float Time=Anim->Montage_GetPosition(ActiveMontage);
    if (bObstructedFall)
    {
        auto* Move = M->GetCharacterMovement();
        const float Blend = FMath::Clamp(float(GetWorld()->GetTimeSeconds() - ObstructedAt) / .35f, 0.f, 1.f);
        Anim->Montage_SetPosition(ActiveMontage, FMath::Lerp(ObstructedPoseTime,
            FMath::Max(ObstructedPoseTime, LandingTime - .08f), FMath::SmoothStep(0.f, 1.f, Blend)));
        if (Move->IsMovingOnGround() && Move->CurrentFloor.IsWalkableFloor())
        {
            // 원래 목표점이 아닌 실제 발밑에서 피해와 파동을 발생
            LandingPoint = Move->CurrentFloor.HitResult.ImpactPoint;
            Anim->Montage_SetPosition(ActiveMontage, LandingTime);
            CompleteLanding();
        }
        else if (GetWorld()->GetTimeSeconds() - ObstructedAt > 5.)
        {
            // 바닥 없는 곳이나 잘못된 충돌에 걸려도 공격 상태가 영구 유지되지 않음
            CancelJump();
        }
        return;
    }
    // 고정 이후에는 타깃을 다시 읽지 않음. 회피로 벗어나면 원래 착지점에 떨어짐
    if (!bLocked)
    {
        if (!Target.IsValid()) { CancelJump(); return; }
        FVector Ground;
        if (Time < ApexTime && FindLandingGround(Target->GetActorLocation(),Ground)) LandingPoint=Ground;
        if (Time >= ApexTime)
        {
            bLocked=true;
            UE_LOG(LogTemp,Log,TEXT("[ChampionJump] Apex lock %s"),*LandingPoint.ToString());
        }
        if (Warning) { Warning->SetActorLocation(LandingPoint+FVector(0,0,2)); Warning->ForceNetUpdate(); }
        const FVector Direction=LandingPoint-M->GetActorLocation();
        if (!Direction.IsNearlyZero()) M->SetActorRotation(FRotator(0,Direction.Rotation().Yaw,0));
    }
    if (bLanded)
    {
        // 충격을 받아내는 앞부분만 남기고 후속 준비로 전환. 이어갈 대상이 없으면 기존 회복 유지
        if (S->bJumpSlamFollowWithCharge && Target.IsValid()
            && GetWorld()->GetTimeSeconds()-LandedAt >= FMath::Max(0.f,S->JumpFollowupPrepareDelay))
        {
            const auto* Melee=M->GetMeleeAbilityClass().GetDefaultObject();
            const float Distance=FVector::Dist2D(M->GetActorLocation(),Target->GetActorLocation());
            auto* AI=Cast<AAIController>(M->GetController());
            if ((Melee && Melee->CanStartMeleeAttack(M,Target.Get()))
                || (AI && Distance>=S->ApproachMinDistance && Distance<=S->ApproachMaxDistance && AI->LineOfSightTo(Target.Get())))
            { FinishJump(); return; }
        }
        return;
    }
    if (Time < TakeoffTime) return;
    auto* Move=M->GetCharacterMovement(); auto* Capsule=M->GetCapsuleComponent();
    if (!bAirborne)
    {
        bAirborne=true; StartLocation=M->GetActorLocation(); Move->DisableMovement();
        // 공중 구간만 속도 변경. ASC를 통해 클라이언트 몽타주 속도에도 전달
        GetAbilitySystemComponentFromActorInfo()->CurrentMontageSetPlayRate(AirPlayRate);
        for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
            if ((*It)->IsPlayerControlled() && !Capsule->GetMoveIgnoreActors().Contains(*It))
            { Capsule->IgnoreActorWhenMoving(*It,true); AddedMovementIgnores.Add(*It); }
    }
    const FVector End=LandingPoint+FVector(0,0,Capsule->GetScaledCapsuleHalfHeight()+2.f);
    const FVector Desired=FlightPosition(StartLocation,End,Time,TakeoffTime,ApexTime,LandingTime,Height);
    FHitResult Hit;
    for (;;)
    {
        bool bHitProjectile;
        TWeakObjectPtr<AActor> Projectile;
        {
            // Classify before the hit callback applies damage and potentially destroys the projectile.
            FScopedMovementUpdate Step(Capsule, EScopedUpdate::DeferredUpdates);
            M->SetActorLocation(Desired, true, &Hit, ETeleportType::None);
            bHitProjectile = Hit.bBlockingHit && WHChampionObstacle::IsProjectile(Hit);
            Projectile = Hit.GetActor();
        }
        if (!IsActive() || !Monster.IsValid() || M->IsDead()) return;
        if (!bHitProjectile) break;
        if (AActor* Remaining = Projectile.Get())
        {
            if (Capsule->GetMoveIgnoreActors().Contains(Remaining)) break;
            Capsule->IgnoreActorWhenMoving(Remaining, true);
            AddedMovementIgnores.Add(Remaining);
        }
        // Resume the untravelled segment with a fresh sweep, including any wall behind the spell.
        Hit = FHitResult();
    }
    // 벽·천장 충돌은 공격 취소가 아니라 그 자리에서 낙하로 전환
    // 공중에서 피해를 주지 않고 실제 바닥 접촉을 기다림
    if (Hit.bBlockingHit && !(Time >= LandingTime-.025f && Move->IsWalkable(Hit) && FVector::Dist2D(M->GetActorLocation(),End)<10.f))
    {
        UE_LOG(LogTemp,Log,TEXT("[ChampionJump] Obstructed, falling: %s"),*GetNameSafe(Hit.GetActor()));
        bLocked = true; bObstructedFall = true;
        ObstructedAt = GetWorld()->GetTimeSeconds();
        ObstructedPoseTime = FMath::Min(Time, LandingTime);
        // 착지 직전 자세로 부드럽게 진행한 뒤 지면 접촉까지 유지
        // 타격 구간은 실제 착지에서만 실행
        GetAbilitySystemComponentFromActorInfo()->CurrentMontageSetPlayRate(0.f);
        Move->StopMovementImmediately();
        Move->SetMovementMode(MOVE_Falling);
        FVector Ground;
        if (FindLandingGround(M->GetActorLocation(), Ground)) LandingPoint = Ground;
        if (Warning)
        {
            Warning->SetActorLocation(LandingPoint + FVector(0,0,2));
            Warning->InitializeWarning(Radius, 5.f);
            Warning->ForceNetUpdate();
        }
        return;
    }
    if (Time >= LandingTime) CompleteLanding();
}
void UWHChampionJumpSlamAbility::CompleteLanding()
{
    auto* M = Monster.Get();
    auto* S = M ? M->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
    if (!IsActive() || !M || !S || bLanded) return;
    bObstructedFall = false;
        bLanded=true; bAirborne=false;
        LandedAt=GetWorld()->GetTimeSeconds(); S->JumpLandedAt=LandedAt;
        // 착지 이후 회복 동작은 원래 속도로 되돌림
        GetAbilitySystemComponentFromActorInfo()->CurrentMontageSetPlayRate(PlayRate);
        if (Warning) { Warning->Destroy(); Warning=nullptr; }
        RestoreMovement(false);
        ApplyLandingDamage();
        if (IsActive() && !M->IsDead() && S->JumpShockwaveRadius > 0.f)
        {
            const FTransform WaveTransform(FRotator(-90,0,0),LandingPoint+FVector(0,0,2));
            auto* Wave=GetWorld()->SpawnActorDeferred<AWHChampionLandingShockwave>(AWHChampionLandingShockwave::StaticClass(),WaveTransform,M,M,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            if (Wave)
            {
                Wave->InitializeWave(S->JumpShockwaveRadius,S->JumpShockwaveTravelTime,S->JumpShockwaveStaggerTime);
                Wave->FinishSpawning(WaveTransform);
            }
        }
}
void UWHChampionJumpSlamAbility::ApplyLandingDamage()
{
    auto* M=Monster.Get(); auto* S=M ? M->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
    if (!IsActive() || !M || !M->HasAuthority() || M->IsDead() || !S) return;
    UWHMonsterAudioComponent::Emit(M,TEXT("GroundImpact"),LandingPoint);
    UWHMonsterAudioComponent::Emit(M,TEXT("Shockwave"),LandingPoint);
    if (S->JumpSlamDamageMultiplier<=0.f) return;
    AWHBossFallingRock::BreakInWave(M,LandingPoint,0.f,Radius);
    for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
    {
        auto* V=*It; if (!V->IsPlayerControlled()) continue;
        const FVector Location=V->GetActorLocation();
        const float FootZ=Location.Z-V->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        if (FMath::Abs(FootZ-LandingPoint.Z)>80.f || FVector::Dist2D(Location,LandingPoint)>Radius+V->GetCapsuleComponent()->GetScaledCapsuleRadius()) continue;
        auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(V);
        if (!ASC || FWHCombatStatics::IsInvulnerable(ASC) || ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) continue;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(ChampionJumpDamageWall),false,M); Q.AddIgnoredActor(V);
        FHitResult Cover;
        if (TraceJumpGeometry(*GetWorld(), Cover, LandingPoint+FVector(0,0,20), Location, Q)) continue;
        auto Spec=MakeOutgoingGameplayEffectSpec(S->JumpSlamDamageEffect.Get()); if (!Spec.IsValid()) continue;
        Spec.Data->SetSetByCallerMagnitude(WHDamageTags::SetByCaller_Coefficient,S->JumpSlamDamageMultiplier);
        Spec.Data->AddDynamicAssetTag(FGameplayTag::RequestGameplayTag(TEXT("Combat.Damage.Melee")));
        Spec.Data->GetContext().AddHitResult(FHitResult(V,V->GetCapsuleComponent(),Location,FVector::UpVector),true);
        ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
        UE_LOG(LogTemp,Log,TEXT("[ChampionJump] Land hit: %s"),*GetNameSafe(V));
        if (!IsActive() || M->IsDead()) return;
    }
}
void UWHChampionJumpSlamAbility::RestoreMovement(bool bInAir)
{
    auto* M=Monster.Get(); if (!M || !bSettingsSaved) return;
    for (const auto& A:AddedMovementIgnores) if (A.IsValid()) M->GetCapsuleComponent()->IgnoreActorWhenMoving(A.Get(),false);
    AddedMovementIgnores.Reset();
    auto* Move=M->GetCharacterMovement();
    // 사망한 래그돌의 이동을 다시 켜지 않음. 공중 취소는 낙하로 전환해서 공중 정지를 방지
    if (!M->IsDead()) { Move->StopMovementImmediately(); Move->SetMovementMode(bInAir ? MOVE_Falling : static_cast<EMovementMode>(SavedMovementMode),SavedCustomMode); }
}
void UWHChampionJumpSlamAbility::FinishJump()
{
    // 공중 충돌 후 낙하 중에는 몽타주 완료로 착지 검사를 먼저 끊지 않음
    if (bObstructedFall && bAirborne) return;
    EndAbility(CurrentSpecHandle,CurrentActorInfo,CurrentActivationInfo,true,!bLanded);
}
void UWHChampionJumpSlamAbility::CancelJump()
{
    EndAbility(CurrentSpecHandle,CurrentActorInfo,CurrentActivationInfo,true,true);
}
void UWHChampionJumpSlamAbility::EndAbility(const FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* ActorInfo,
    const FGameplayAbilityActivationInfo ActivationInfo,bool bReplicateEndAbility,bool bWasCancelled)
{
    if (!IsEndAbilityValid(Handle,ActorInfo)) return;
    if (ScopeLockCount>0) { Super::EndAbility(Handle,ActorInfo,ActivationInfo,bReplicateEndAbility,bWasCancelled); return; }
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(UpdateTimer);
    if (Warning) { Warning->Destroy(); Warning=nullptr; }
    RestoreMovement(bAirborne);
    if (bSettingsSaved && Monster.IsValid())
    {
        Monster->bUseControllerRotationYaw=bSavedControllerYaw;
        Monster->GetCharacterMovement()->bUseControllerDesiredRotation=bSavedDesiredRotation;
        Monster->GetCharacterMovement()->bOrientRotationToMovement=bSavedOrientMovement;
    }
    if (bRootMotionSaved && Monster.IsValid())
        if (auto* Anim = Monster->GetMesh()->GetAnimInstance())
            Anim->SetRootMotionMode(ERootMotionMode::Type(SavedRootMotionMode));
    bRootMotionSaved = false; bObstructedFall = false;
    bSettingsSaved=false; bAirborne=false; Monster.Reset(); Target.Reset(); ActiveMontage=nullptr;
    Super::EndAbility(Handle,ActorInfo,ActivationInfo,bReplicateEndAbility,bWasCancelled);
}
