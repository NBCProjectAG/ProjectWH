#include "WHChampionJumpSlamAbility.h"
#include "WH/Monster/Audio/WHMonsterAudioComponent.h"
#include "WHBossFallingRock.h"
#include "WHChampionCombatComponent.h"
#include "WH/Monster/Ability/WHMonsterMeleeAbility.h"
#include "WHChampionArena.h"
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
#include "TimerManager.h"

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
    if (!GetWorld()->LineTraceSingleByChannel(Hit, Wanted + FVector(0,0,100), Wanted-FVector(0,0,600), ECC_Visibility, Query)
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
    FHitResult Hit; M->SetActorLocation(Desired,true,&Hit,ETeleportType::None);
    // 바닥까지의 마지막 수 cm만 착지로 인정. 벽·천장에 부딪힌 경우 피해를 발생시키지 않음
    if (Hit.bBlockingHit && !(Time >= LandingTime-.025f && Move->IsWalkable(Hit) && FVector::Dist2D(M->GetActorLocation(),End)<10.f))
    { UE_LOG(LogTemp,Log,TEXT("[ChampionJump] Obstructed: %s"),*GetNameSafe(Hit.GetActor())); CancelJump(); return; }
    if (Time >= LandingTime)
    {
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
        if (GetWorld()->LineTraceTestByChannel(LandingPoint+FVector(0,0,20),Location,ECC_Visibility,Q)) continue;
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
    bSettingsSaved=false; bAirborne=false; Monster.Reset(); Target.Reset(); ActiveMontage=nullptr;
    Super::EndAbility(Handle,ActorInfo,ActivationInfo,bReplicateEndAbility,bWasCancelled);
}
