#include "WHGoblinShieldMeleeAbility.h"
#include "WHGoblinShieldRushComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Monster/Hitbox/WHMonsterWeaponHitbox.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "Engine/World.h"

bool UWHGoblinShieldMeleeAbility::CanRush(const AWHMonsterCharacterBase* M,const AActor* Target) const
{
    if (!IsValid(M) || M->IsDead() || !IsValid(Target)) return false;
    const auto* C=M->FindComponentByClass<UWHGoblinShieldRushComponent>();
    if (!C || !C->bEnableRush || C->bRushActive || M->GetWorld()->GetTimeSeconds()<C->NextRushTime) return false;
    const float Distance=FVector::Dist2D(M->GetActorLocation(),Target->GetActorLocation());
    if (Distance<FMath::Max(0.f,C->MinDistance) || Distance>FMath::Max(C->MinDistance,C->MaxDistance)
        || FMath::Abs(M->GetActorLocation().Z-Target->GetActorLocation().Z)>AttackMaxHeightDifference) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ShieldRushSight),false,M);Query.AddIgnoredActor(Target);
    return !M->GetWorld()->LineTraceTestByChannel(M->GetActorLocation(),Target->GetActorLocation(),ECC_Visibility,Query);
}
bool UWHGoblinShieldMeleeAbility::CanStartMeleeAttack(const AWHMonsterCharacterBase* M,const AActor* Target) const
{
    return CanRush(M,Target) || Super::CanStartMeleeAttack(M,Target);
}
void UWHGoblinShieldMeleeAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* Info,const FGameplayAbilityActivationInfo Activation,const FGameplayEventData* Event)
{
    auto* M=Info ? Cast<AWHMonsterCharacterBase>(Info->AvatarActor.Get()) : nullptr;
    auto* AI=M ? Cast<AAIController>(M->GetController()) : nullptr;
    auto* Target=AI && AI->GetBlackboardComponent() ? Cast<AActor>(AI->GetBlackboardComponent()->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
    if (!CanRush(M,Target)) { Super::ActivateAbility(Handle,Info,Activation,Event);return; }
    UGameplayAbility::ActivateAbility(Handle,Info,Activation,Event);
    auto* C=M->FindComponentByClass<UWHGoblinShieldRushComponent>();
    UWHMonsterWeaponHitbox* Box=nullptr;
    TInlineComponentArray<UWHMonsterWeaponHitbox*> Boxes(M);
    for(auto* Candidate:Boxes) if(Candidate->HitboxId==TEXT("Shield")) { Box=Candidate;break; }
    if (!M->HasAuthority() || !Box || !DamageEffectClass || !M->GetMesh()->GetAnimInstance() || !CommitAbility(Handle,Info,Activation))
    { EndAbility(Handle,Info,Activation,true,true);return; }
    Rusher=M;Settings=C;ShieldBox=Box;bRushing=true;
    C->bRushActive=true;C->NextRushTime=GetWorld()->GetTimeSeconds()+FMath::Max(0.f,C->Cooldown);
    auto* Move=M->GetCharacterMovement();auto* Anim=M->GetMesh()->GetAnimInstance();
    bSavedYaw=M->bUseControllerRotationYaw;bSavedDesired=Move->bUseControllerDesiredRotation;bSavedOrient=Move->bOrientRotationToMovement;
    SavedRootMotionMode=static_cast<uint8>(Anim->RootMotionMode.GetValue());
    M->bUseControllerRotationYaw=false;Move->bUseControllerDesiredRotation=false;Move->bOrientRotationToMovement=false;
    Anim->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
    if(AI) AI->StopMovement();Move->StopMovementImmediately();
    // 준비 동작에서 상대를 향하고, 실제 돌진이 시작되면 그 방향으로 고정한다.
    M->SetActorRotation(FRotator(0,(Target->GetActorLocation()-M->GetActorLocation()).Rotation().Yaw,0));
    if (!M->StartBlocking()) { EndAbility(Handle,Info,Activation,true,true);return; }
    Box->BeginAttack();Box->RepeatHitInterval=FMath::Max(.1f,C->HitInterval);
    Box->OnWeaponContact.AddUniqueDynamic(this,&ThisClass::OnRushHit);
    StartedAt=GetWorld()->GetTimeSeconds();
    GetWorld()->GetTimerManager().SetTimer(RushTimer,this,&ThisClass::TickRush,.016f,true);
}
void UWHGoblinShieldMeleeAbility::TickRush()
{
    auto* M=Rusher.Get();auto* C=Settings.Get();auto* Box=ShieldBox.Get();
    if (!IsActive() || !M || !C || !Box || M->IsDead() || !M->IsBlocking())
    { EndAbility(CurrentSpecHandle,CurrentActorInfo,CurrentActivationInfo,true,true);return; }
    const float Time=GetWorld()->GetTimeSeconds()-StartedAt;
    const float Prepare=FMath::Max(.1f,C->PrepareTime),Duration=FMath::Max(.1f,C->Duration);
    if(Time>=Prepare+Duration) { EndAbility(CurrentSpecHandle,CurrentActorInfo,CurrentActivationInfo,true,false);return; }
    if(Time<Prepare)return;
    auto* Move=M->GetCharacterMovement();
    if (!MotionId)
    {
        // 캐릭터 이동 컴포넌트로 밀어 벽과 바닥 충돌을 그대로 적용한다. 순간이동은 사용하지 않는다.
        auto Motion=MakeShared<FRootMotionSource_ConstantForce>();
        Motion->InstanceName=TEXT("GoblinShieldRush");Motion->Priority=900;
        Motion->AccumulateMode=ERootMotionAccumulateMode::Override;Motion->Duration=Duration;
        Motion->Force=M->GetActorForwardVector()*FMath::Max(1.f,C->Speed);
        Motion->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
        Motion->FinishVelocityParams.Mode=ERootMotionFinishVelocityMode::SetVelocity;Motion->FinishVelocityParams.SetVelocity=FVector::ZeroVector;
        MotionId=Move->ApplyRootMotionSource(Motion);Box->OpenWindow();
    }
    // 플레이어에 막힌 경우는 방패로 계속 압박하지만, 지형 벽을 만났으면 즉시 끝낸다.
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ShieldRushWall),false,M);
    FCollisionObjectQueryParams Objects;Objects.AddObjectTypesToQuery(ECC_WorldStatic);Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    TArray<FHitResult> Hits;
    const FVector Start=M->GetActorLocation();
    GetWorld()->SweepMultiByObjectType(Hits,Start,Start+M->GetActorForwardVector()*20.f,FQuat::Identity,Objects,
        FCollisionShape::MakeCapsule(M->GetCapsuleComponent()->GetScaledCapsuleRadius(),FMath::Max(M->GetCapsuleComponent()->GetScaledCapsuleRadius(),M->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()-8.f)),Query);
    if (Hits.ContainsByPredicate([](const FHitResult& Hit)
    {
        return Hit.GetComponent() && !Cast<APawn>(Hit.GetActor()) &&
            Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn)==ECR_Block;
    }))
        EndAbility(CurrentSpecHandle,CurrentActorInfo,CurrentActivationInfo,true,false);
}
void UWHGoblinShieldMeleeAbility::OnRushHit(const FHitResult& Hit)
{
    if(!bRushing)return;
    const FName OriginalId=DamageId;
    if(auto* C=Settings.Get();C && !C->RushDamageId.IsNone()) DamageId=C->RushDamageId;
    OnWeaponHit(Hit);DamageId=OriginalId;
}
void UWHGoblinShieldMeleeAbility::EndAbility(const FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* Info,const FGameplayAbilityActivationInfo Activation,bool Replicate,bool Cancelled)
{
    if(!IsEndAbilityValid(Handle,Info))return;
    if(ScopeLockCount>0) { Super::EndAbility(Handle,Info,Activation,Replicate,Cancelled);return; }
    if(bRushing)
    {
        GetWorld()->GetTimerManager().ClearTimer(RushTimer);
        if(auto* Box=ShieldBox.Get()) { Box->OnWeaponContact.RemoveDynamic(this,&ThisClass::OnRushHit);Box->EndAttack(); }
        if(auto* M=Rusher.Get())
        {
            auto* Move=M->GetCharacterMovement();if(MotionId)Move->RemoveRootMotionSourceByID(MotionId);
            Move->StopMovementImmediately();M->StopBlocking();
            M->bUseControllerRotationYaw=bSavedYaw;Move->bUseControllerDesiredRotation=bSavedDesired;Move->bOrientRotationToMovement=bSavedOrient;
            if(auto* Anim=M->GetMesh()->GetAnimInstance())Anim->SetRootMotionMode(static_cast<ERootMotionMode::Type>(SavedRootMotionMode));
        }
        if(auto* C=Settings.Get())C->bRushActive=false;
        MotionId=0;bRushing=false;ShieldBox.Reset();Settings.Reset();Rusher.Reset();
    }
    Super::EndAbility(Handle,Info,Activation,Replicate,Cancelled);
}
