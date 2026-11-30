#include "WHChampionBackstepAbility.h"
#include "WH/Monster/Boss/Champion/WHChampionCombatComponent.h"
#include "WH/Monster/Boss/Shared/WHChampionArena.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Combat/WHPersistentField.h"
#include "Components/SphereComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "AbilitySystemComponent.h"
#include "AIController.h"
#include "NavigationSystem.h"
#include "EngineUtils.h"
#include "UObject/UnrealType.h"

UWHChampionBackstepAbility::UWHChampionBackstepAbility()
{
    InstancingPolicy=EGameplayAbilityInstancingPolicy::InstancedPerActor;
    NetExecutionPolicy=EGameplayAbilityNetExecutionPolicy::ServerOnly;
    const auto Busy=FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"));
    ActivationOwnedTags.AddTag(Busy); ActivationBlockedTags.AddTag(Busy);
    ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")));
    ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Staggered")));
}

bool UWHChampionBackstepAbility::IsThreatAt(const AActor* Actor, const FVector& Location, float Radius, float HalfHeight)
{
    const auto* Field=Cast<AWHPersistentField>(Actor);
    if(!IsValid(Field) || Field->IsActorBeingDestroyed() || !Field->GetInstigator() || !Field->GetInstigator()->IsPlayerControlled())return false;
    const auto* Sphere=Cast<USphereComponent>(Field->GetRootComponent());
    if(!Sphere || Sphere->GetCollisionEnabled()==ECollisionEnabled::NoCollision)return false;
    // 공통 전투 코드를 바꾸지 않고 기존 UPROPERTY의 소멸 연출 시간을 읽는다.
    // 장판은 피해 종료 뒤에도 이 시간만큼 살아 있으므로 이펙트만 남았을 때는 반응하지 않는다.
    const auto* Fade=FindFProperty<FFloatProperty>(Field->GetClass(),TEXT("VFXFadeOutTime"));
    if(!Fade || Field->GetLifeSpan()<=Fade->GetPropertyValue_InContainer(Field))return false;
    const FVector D=Location-Sphere->GetComponentLocation();
    const float R=Sphere->GetScaledSphereRadius();
    const float Z=FMath::Max(0.f,FMath::Abs(D.Z)-HalfHeight);
    const float XY=FMath::Max(0.f,D.Size2D()-Radius);
    return XY*XY+Z*Z<=R*R;
}

bool UWHChampionBackstepAbility::FindSafeDestination(AWHMonsterCharacterBase* M, UWHChampionCombatComponent* S, FVector& Out) const
{
    auto* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(M->GetWorld());
    if(!Nav || !M->GetCharacterMovement()->IsMovingOnGround())return false;
    const auto* Capsule=M->GetCapsuleComponent();
    const float R=Capsule->GetScaledCapsuleRadius(), H=Capsule->GetScaledCapsuleHalfHeight();
    const FVector Start=M->GetActorLocation(), Back=-M->GetActorForwardVector().GetSafeNormal2D();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ChampionBackstep),false,M);
    // 먼 지점부터 확인하되 안전한 착지점이 없으면 억지로 점프하지 않는다.
    for(float Scale:{1.f,.85f,.7f})
    {
        const float Distance=FMath::Clamp(S->BackstepDistance,50.f,600.f)*Scale;
        FVector End=Start+Back*Distance;
        FNavLocation Ground;
        if(!Nav->ProjectPointToNavigation(End-FVector(0,0,H),Ground,FVector(40,40,80)))continue;
        End.Z=Ground.Location.Z+H+2.f;
        if(FVector::Dist2D(End,Ground.Location)>40.f || FMath::Abs(End.Z-Start.Z)>35.f)continue;
        if(S->CombatArena && !S->CombatArena->ContainsLocation(End))continue;
        if(M->GetWorld()->SweepTestByProfile(Start,End,FQuat::Identity,Capsule->GetCollisionProfileName(),
            FCollisionShape::MakeCapsule(R,H-2.f),Query))continue;
        bool Safe=true;
        // 양 끝만 바닥이어도 중간에 절벽이 있을 수 있어 이동 구간의 바닥도 확인한다.
        for(int32 I=1;I<=6 && Safe;++I)
        {
            const FVector P=FMath::Lerp(Start,End,I/6.f);
            FHitResult Floor;
            Safe=M->GetWorld()->LineTraceSingleByChannel(Floor,P,P-FVector(0,0,H+45.f),ECC_Visibility,Query)
                && Floor.ImpactNormal.Z>=M->GetCharacterMovement()->GetWalkableFloorZ();
        }
        for(TActorIterator<AWHPersistentField> It(M->GetWorld());It && Safe;++It)
            if(IsThreatAt(*It,End,R+S->BackstepSafetyMargin,H))Safe=false;
        if(Safe){Out=End;return true;}
    }
    return false;
}

bool UWHChampionBackstepAbility::PollThreat(AWHMonsterCharacterBase* M, UWHChampionCombatComponent* S)
{
    if(!M || !S || !S->bEnableHazardBackstep || !M->HasAuthority() || M->IsDead())return false;
    const double Now=M->GetWorld()->GetTimeSeconds();
    if(Now-LastPollAt>.25)ThreatSince=-1.; // 공격 중 기다린 시간을 회피 반응 시간으로 세지 않는다.
    LastPollAt=Now;
    if(Now<NextAllowedAt)return false;
    // 검사 사이 프레임에도 준비가 끝난 반응은 유지한다.
    // 여기서 false를 돌려주면 같은 틱의 일반 돌진 선택이 장판 대응을 가로챌 수 있다.
    if(Now<NextScanAt)return ThreatSince>=0. && Now-ThreatSince>=FMath::Max(0.f,S->BackstepReactionDelay);
    NextScanAt=Now+.1;
    const auto* C=M->GetCapsuleComponent(); bool Threat=false;
    for(TActorIterator<AWHPersistentField> It(M->GetWorld());It;++It)
        if(IsThreatAt(*It,M->GetActorLocation(),C->GetScaledCapsuleRadius(),C->GetScaledCapsuleHalfHeight())){Threat=true;break;}
    if(!Threat){ThreatSince=-1.;return false;}
    if(ThreatSince<0.)ThreatSince=Now;
    return Now-ThreatSince>=FMath::Max(0.f,S->BackstepReactionDelay);
}

void UWHChampionBackstepAbility::ConsumeThreatResponse(UWHChampionCombatComponent* S)
{
    NextAllowedAt=GetWorld()->GetTimeSeconds()+FMath::Max(.1f,S->BackstepCooldown);
    ThreatSince=-1.;
}

void UWHChampionBackstepAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* ActorInfo,
    const FGameplayAbilityActivationInfo ActivationInfo,const FGameplayEventData* TriggerEventData)
{
    Super::ActivateAbility(Handle,ActorInfo,ActivationInfo,TriggerEventData);
    Monster=ActorInfo?Cast<AWHMonsterCharacterBase>(ActorInfo->AvatarActor.Get()):nullptr;
    auto* M=Monster.Get(); auto* S=M?M->FindComponentByClass<UWHChampionCombatComponent>():nullptr;
    auto* Montage=S?S->BackstepMontage.LoadSynchronous():nullptr;
    auto* Anim=M?M->GetMesh()->GetAnimInstance():nullptr;
    if(!M || !S || !Anim || !Montage || !FindSafeDestination(M,S,Destination) || !CommitAbility(Handle,ActorInfo,ActivationInfo)) {CancelStep();return;}
    ConsumeThreatResponse(S);
    if(auto* AI=Cast<AAIController>(M->GetController()))AI->StopMovement();
    auto* Move=M->GetCharacterMovement();Move->StopMovementImmediately();
    SavedYaw=M->bUseControllerRotationYaw;SavedDesired=Move->bUseControllerDesiredRotation;SavedOrient=Move->bOrientRotationToMovement;
    SavedRootScale=M->GetAnimRootMotionTranslationScale();SavedRootMode=uint8(Anim->RootMotionMode);bSaved=true;
    M->bUseControllerRotationYaw=false;Move->bUseControllerDesiredRotation=false;Move->bOrientRotationToMovement=false;
    Anim->SetRootMotionMode(ERootMotionMode::RootMotionFromMontagesOnly);
    // 원본 이동량은 180cm. 포즈는 그대로 두고 캡슐 이동량만 안전한 거리로 맞춘다.
    M->SetAnimRootMotionTranslationScale(FVector::Dist2D(M->GetActorLocation(),Destination)/180.f);
    auto* Task=UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this,NAME_None,Montage,FMath::Max(.1f,S->BackstepPlayRate),NAME_None,true,M->GetAnimRootMotionTranslationScale());
    if(!Task){CancelStep();return;}
    Task->OnCompleted.AddDynamic(this,&ThisClass::FinishStep);
    Task->OnInterrupted.AddDynamic(this,&ThisClass::CancelStep);Task->OnCancelled.AddDynamic(this,&ThisClass::CancelStep);
    Task->ReadyForActivation();
}
void UWHChampionBackstepAbility::FinishStep(){EndAbility(CurrentSpecHandle,CurrentActorInfo,CurrentActivationInfo,true,false);}
void UWHChampionBackstepAbility::CancelStep(){EndAbility(CurrentSpecHandle,CurrentActorInfo,CurrentActivationInfo,true,true);}
void UWHChampionBackstepAbility::EndAbility(const FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* ActorInfo,
    const FGameplayAbilityActivationInfo ActivationInfo,bool bReplicateEndAbility,bool bWasCancelled)
{
    if(bSaved && Monster.IsValid())
    {
        auto* M=Monster.Get();auto* Move=M->GetCharacterMovement();
        Move->StopMovementImmediately();M->bUseControllerRotationYaw=SavedYaw;Move->bUseControllerDesiredRotation=SavedDesired;Move->bOrientRotationToMovement=SavedOrient;
        M->SetAnimRootMotionTranslationScale(SavedRootScale);
        if(auto* Anim=M->GetMesh()->GetAnimInstance())Anim->SetRootMotionMode(ERootMotionMode::Type(SavedRootMode));
    }
    bSaved=false;Monster.Reset();
    Super::EndAbility(Handle,ActorInfo,ActivationInfo,bReplicateEndAbility,bWasCancelled);
}
