#include "WHChampionTripleStompAbility.h"
#include "WH/Monster/Audio/WHMonsterAudioComponent.h"
#include "WH/Monster/Boss/Champion/WHChampionCombatComponent.h"
#include "WH/Monster/Boss/Shared/WHChampionArena.h"
#include "WHChampionLandingShockwave.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/Combat/WHDamageTypes.h"
#include "AbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayEffect.h"
#include "Engine/World.h"
#include "TimerManager.h"

UWHChampionTripleStompAbility::UWHChampionTripleStompAbility()
{
    InstancingPolicy=EGameplayAbilityInstancingPolicy::InstancedPerActor;
    NetExecutionPolicy=EGameplayAbilityNetExecutionPolicy::ServerOnly;
    const auto Attack=FGameplayTag::RequestGameplayTag(TEXT("State.Attacking"));
    ActivationOwnedTags.AddTag(Attack);ActivationBlockedTags.AddTag(Attack);
    ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")));
    ActivationBlockedTags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Staggered")));
}
float UWHChampionTripleStompAbility::ImpactTime(int32 Index)
{
    return Index==0 ? 1.2f : Index==1 ? 2.2f : 5.2f;
}
float UWHChampionTripleStompAbility::SegmentPlayRate(int32 Next, float First, float Second)
{
    if(Next==1)return (ImpactTime(1)-ImpactTime(0))/FMath::Max(.1f,First);
    if(Next==2)return (ImpactTime(2)-ImpactTime(1))/FMath::Max(.1f,Second);
    return 1.f;
}
float UWHChampionTripleStompAbility::PlaybackDuration(float Length, float First, float Second)
{
    return FMath::Max(0.f,Length-(ImpactTime(2)-ImpactTime(0)))+FMath::Max(.1f,First)+FMath::Max(.1f,Second);
}
void UWHChampionTripleStompAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* ActorInfo,
    const FGameplayAbilityActivationInfo ActivationInfo,const FGameplayEventData* TriggerEventData)
{
    Super::ActivateAbility(Handle,ActorInfo,ActivationInfo,TriggerEventData);
    Monster=ActorInfo ? Cast<AWHMonsterCharacterBase>(ActorInfo->AvatarActor.Get()) : nullptr;
    NextImpact=0;Waves.Reset();bSavedSettings=false;
    auto* M=Monster.Get();auto* S=M ? M->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
    Montage=S ? S->TripleStompMontage.LoadSynchronous() : nullptr;
    if(!M || !M->HasAuthority() || M->IsDead() || !S || !S->bPhaseTwo || !S->bEnableTripleStomp
        || !S->CombatArena || !Montage || Montage->GetPlayLength()<=ImpactTime(2)
        || !M->GetMesh()->GetAnimInstance() || !M->GetCharacterMovement()->IsMovingOnGround()
        || !S->TripleStompDamageEffect.LoadSynchronous() || !CommitAbility(Handle,ActorInfo,ActivationInfo))
    {CancelStomps();return;}
    FirstInterval=FMath::Max(.1f,S->TripleStompFirstToSecondInterval);
    SecondInterval=FMath::Max(.1f,S->TripleStompSecondToThirdInterval);
    if(auto* AI=Cast<AAIController>(M->GetController()))AI->StopMovement();
    M->StopBlocking();auto* Move=M->GetCharacterMovement();Move->StopMovementImmediately();
    bSavedYaw=M->bUseControllerRotationYaw;bSavedDesired=Move->bUseControllerDesiredRotation;bSavedOrient=Move->bOrientRotationToMovement;
    SavedMode=Move->MovementMode;SavedCustomMode=Move->CustomMovementMode;bSavedSettings=true;
    M->bUseControllerRotationYaw=false;Move->bUseControllerDesiredRotation=false;Move->bOrientRotationToMovement=false;
    Move->DisableMovement();
    auto* Task=UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this,NAME_None,Montage,1.f,NAME_None,true);
    if(!Task){CancelStomps();return;}
    Task->OnCompleted.AddDynamic(this,&ThisClass::CompleteStomps);
    Task->OnInterrupted.AddDynamic(this,&ThisClass::CancelStomps);Task->OnCancelled.AddDynamic(this,&ThisClass::CancelStomps);
    GetWorld()->GetTimerManager().SetTimer(UpdateTimer,this,&ThisClass::UpdateStomps,1.f/60.f,true);
    Task->ReadyForActivation();
}
void UWHChampionTripleStompAbility::UpdateStomps()
{
    auto* M=Monster.Get();if(!IsActive() || !M || M->IsDead()){CancelStomps();return;}
    auto* Anim=M->GetMesh()->GetAnimInstance();if(!Anim || !Anim->Montage_IsPlaying(Montage))return;
    const float Position=Anim->Montage_GetPosition(Montage);
    while(NextImpact<3 && Position>=ImpactTime(NextImpact))
    {
        SpawnWave(NextImpact++);
        if(!IsActive())return;
        // 판정은 계속 원본 몽타주의 착지 위치를 따른다. 타이머만 바꾸면 발과 파동이 어긋나므로
        // 착지 직후 다음 구간의 재생속도를 바꾼다. ASC 경로로 변경해 클라이언트에도 전달한다.
        if(auto* ASC=GetAbilitySystemComponentFromActorInfo())
            ASC->CurrentMontageSetPlayRate(SegmentPlayRate(NextImpact,FirstInterval,SecondInterval));
    }
}
void UWHChampionTripleStompAbility::SpawnWave(int32 Index)
{
    auto* M=Monster.Get();auto* S=M ? M->FindComponentByClass<UWHChampionCombatComponent>() : nullptr;
    if(!S || !S->CombatArena){CancelStomps();return;}
    // 실제 왼발 바로 아래를 중심으로 사용. 캡슐 앞 임의 거리에서 원을 생성하지 않음.
    FVector Center=M->GetMesh()->GetSocketLocation(TEXT("Ankle_L"));
    FCollisionQueryParams Query(SCENE_QUERY_STAT(TripleStompFloor),false,M);
    FHitResult Ground;
    if(GetWorld()->LineTraceSingleByChannel(Ground,Center+FVector(0,0,100),Center-FVector(0,0,400),ECC_WorldStatic,Query))Center=Ground.ImpactPoint;
    else Center.Z=M->GetActorLocation().Z-M->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    Center.Z+=2.f;
    UWHMonsterAudioComponent::Emit(M,TEXT("GroundImpact"),Center);
    UWHMonsterAudioComponent::Emit(M,TEXT("Shockwave"),Center);
    float Radius=Index==0 ? FMath::Max(1.f,S->TripleStompFirstRadius) : FMath::Max(S->TripleStompFirstRadius,S->TripleStompSecondRadius);
    if(Index==2)
    {
        // 보스가 방 한쪽에 있어도 반대쪽 모서리까지 덮음. 상자의 회전·스케일도 반영.
        const auto* Bounds=S->CombatArena->Bounds.Get();const FVector Extent=Bounds->GetUnscaledBoxExtent();
        for(int32 X : {-1,1})for(int32 Y : {-1,1})
        {
            const FVector Corner=Bounds->GetComponentTransform().TransformPosition(FVector(X*Extent.X,Y*Extent.Y,0));
            Radius=FMath::Max(Radius,FVector::Dist2D(Center,Corner)+100.f);
        }
    }
    auto Spec=MakeOutgoingGameplayEffectSpec(S->TripleStompDamageEffect.Get());if(!Spec.IsValid()){CancelStomps();return;}
    Spec.Data->SetSetByCallerMagnitude(WHDamageTags::SetByCaller_Coefficient,FMath::Max(0.f,S->TripleStompDamageMultipliers[Index]));
    const FTransform Transform(FRotator::ZeroRotator,Center);
    auto* Wave=GetWorld()->SpawnActorDeferred<AWHChampionLandingShockwave>(AWHChampionLandingShockwave::StaticClass(),Transform,M,M,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(!Wave){CancelStomps();return;}
    Wave->InitializeWave(Radius,Radius/FMath::Max(100.f,S->TripleStompWaveSpeed),.25f);
    Wave->ConfigureDamage(Spec,S->CombatArena,S->TripleStompJumpClearance,1.f+Index*.2f);
    Wave->FinishSpawning(Transform);Waves.Add(Wave);
    UE_LOG(LogTemp,Log,TEXT("[ChampionTripleStomp] Impact=%d MontageTime=%.2f Radius=%.0f"),Index+1,ImpactTime(Index),Radius);
}
void UWHChampionTripleStompAbility::CompleteStomps()
{
    EndAbility(CurrentSpecHandle,CurrentActorInfo,CurrentActivationInfo,true,NextImpact!=3);
}
void UWHChampionTripleStompAbility::CancelStomps()
{
    EndAbility(CurrentSpecHandle,CurrentActorInfo,CurrentActivationInfo,true,true);
}
void UWHChampionTripleStompAbility::EndAbility(const FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* ActorInfo,
    const FGameplayAbilityActivationInfo ActivationInfo,bool bReplicateEndAbility,bool bWasCancelled)
{
    if(!IsEndAbilityValid(Handle,ActorInfo))return;
    GetWorld()->GetTimerManager().ClearTimer(UpdateTimer);
    // 취소된 발구르기의 속도를 다른 몽타주에 적용하지 않는다.
    if(auto* ASC=GetAbilitySystemComponentFromActorInfo();ASC && ASC->GetCurrentMontage()==Montage)
        ASC->CurrentMontageSetPlayRate(1.f);
    if(bWasCancelled)for(auto& Wave:Waves)if(Wave.IsValid())Wave->Destroy();
    Waves.Reset();
    if(auto* M=Monster.Get();M && bSavedSettings)
    {
        auto* Move=M->GetCharacterMovement();M->bUseControllerRotationYaw=bSavedYaw;
        Move->bUseControllerDesiredRotation=bSavedDesired;Move->bOrientRotationToMovement=bSavedOrient;
        if(!M->IsDead())Move->SetMovementMode(static_cast<EMovementMode>(SavedMode),SavedCustomMode);
    }
    bSavedSettings=false;
    Super::EndAbility(Handle,ActorInfo,ActivationInfo,bReplicateEndAbility,bWasCancelled);
}

