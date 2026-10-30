#include "WHArcherArcComponent.h"
#include "AIController.h"
#include "WH/Monster/AI/WHMonsterAIController.h"
#include "EngineUtils.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISense_Sight.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "DrawDebugHelpers.h"
#include "Net/UnrealNetwork.h"
#include "UObject/UnrealType.h"
#include "WH/Monster/WHMonsterCharacterBase.h"

namespace
{
    template<class T> const T* ArrowTemplate(UClass* Class)
    {
        if (!Class) return nullptr;
        if (const auto* C=Class->GetDefaultObject<AActor>()->FindComponentByClass<T>()) return C;
        for (UClass* K=Class;K;K=K->GetSuperClass())
            if (const auto* B=Cast<UBlueprintGeneratedClass>(K); B && B->SimpleConstructionScript)
                for (const auto* N:B->SimpleConstructionScript->GetAllNodes())
                    if (const auto* C=Cast<T>(N->ComponentTemplate)) return C;
        return nullptr;
    }
}
UWHArcherArcComponent::UWHArcherArcComponent()
{
    PrimaryComponentTick.bCanEverTick=true;
    SetIsReplicatedByDefault(true);
}
USceneComponent* UWHArcherArcComponent::FindSpawnPoint() const
{
    TInlineComponentArray<USceneComponent*> Components(GetOwner());
    for (auto* C:Components) if (C->GetFName()==TEXT("ArrowSpawnPoint")) return C;
    return nullptr;
}
float UWHArcherArcComponent::GetArrowGravity() const
{
    const auto* Move=ArrowTemplate<UProjectileMovementComponent>(ArrowClass);
    return GetWorld()->GetGravityZ()*(Move ? Move->ProjectileGravityScale : 1.f);
}
float UWHArcherArcComponent::GetArrowRadius() const
{
    const auto* Shape=ArrowTemplate<USphereComponent>(ArrowClass);
    return Shape ? Shape->GetScaledSphereRadius() : 2.f;
}
bool UWHArcherArcComponent::SolveVelocity(const FVector& Start,const FVector& End,float Gravity,float Angle,float SpeedLimit,FVector& Velocity)
{
    Velocity=FVector::ZeroVector;
    const FVector Delta=End-Start;const double D=Delta.Size2D();
    if (D<1. || Gravity>=-KINDA_SMALL_NUMBER || !FMath::IsFinite(Angle)) return false;
    const double A=FMath::DegreesToRadians(FMath::Clamp(Angle,1.f,85.f));
    const double C=FMath::Cos(A);const double Denom=2.*C*C*(D*FMath::Tan(A)-Delta.Z);
    if (Denom<=KINDA_SMALL_NUMBER) return false;
    const double Speed=FMath::Sqrt(-Gravity*D*D/Denom);
    if (!FMath::IsFinite(Speed) || Speed>SpeedLimit || Speed<=0.) return false;
    Velocity=Delta.GetSafeNormal2D()*(Speed*C)+FVector::UpVector*(Speed*FMath::Sin(A));
    return true;
}
bool UWHArcherArcComponent::IsPathClear(AActor* Target,const FVector& Start,const FVector& End,const FVector& Velocity,float Gravity) const
{
    const double T=FVector::Dist2D(Start,End)/FMath::Max(1.,Velocity.Size2D());
    if (T<=0. || T>6.) return false;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(ArcherArc),false,GetOwner());Q.AddIgnoredActor(Target);
    const auto* Shape=ArrowTemplate<USphereComponent>(ArrowClass);
    const ECollisionChannel Channel=Shape ? Shape->GetCollisionObjectType() : ECC_WorldDynamic;
    const FCollisionResponseParams Responses(Shape ? Shape->GetCollisionResponseToChannels() : FCollisionResponseContainer(ECR_Block));
    const int32 Count=FMath::Clamp(FMath::CeilToInt(T*60.),2,360);
    FVector Previous=Start;
    for (int32 I=1;I<=Count;++I)
    {
        const double Time=T*I/Count;const FVector Next=Start+Velocity*Time+FVector(0,0,.5*Gravity*Time*Time);
        FHitResult Hit;
        const bool Blocked=GetWorld()->SweepSingleByChannel(Hit,Previous,Next,FQuat::Identity,Channel,
            FCollisionShape::MakeSphere(FMath::Max(1.f,GetArrowRadius())),Q,Responses);
        if (bDrawArcPath) DrawDebugLine(GetWorld(),Previous,Next,Blocked ? FColor::Red : FColor::Green,false,.15f);
        if (Blocked) { if (bDrawArcPath) UE_LOG(LogTemp, Warning, TEXT("ArcherArc blocked: %s / %s start=%s radius=%.2f"), *GetNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent()), *Start.ToString(), GetArrowRadius()); return false; }
        Previous=Next;
    }
    return true;
}
bool UWHArcherArcComponent::FindArc(AActor* Target,const FVector& End,FVector& Velocity) const
{
    auto* Spawn=FindSpawnPoint();if (!Spawn || !ArrowClass) return false;
    const FVector Start=Spawn->GetComponentLocation();const float G=GetArrowGravity();
    const float Begin=FMath::Clamp(ArcAngle,25.f,80.f),EndAngle=FMath::Clamp(MaxArcAngle,Begin,80.f);
    for (float A=Begin;A<=EndAngle+.01f;A+=5.f)
        if (SolveVelocity(Start,End,G,A,MaxLaunchSpeed,Velocity) && IsPathClear(Target,Start,End,Velocity,G)) return true;
    return false;
}
int32 UWHArcherArcComponent::ChooseShot(AActor* Target) const
{
    if (!IsValid(Target) || !GetOwner() || !FindSpawnPoint() || !ArrowClass) return 0;
    const FVector Start=FindSpawnPoint()->GetComponentLocation(),End=GetShotAimLocation(Target);
    const auto* Move=ArrowTemplate<UProjectileMovementComponent>(ArrowClass);
    FVector Velocity;
    // 기존 직사의 속도·중력을 사용해 낮은 포물선부터 검사한다.
    UGameplayStatics::FSuggestProjectileVelocityParameters Params(this,Start,End,Move ? Move->InitialSpeed : 3000.f);
    Params.OverrideGravityZ=GetArrowGravity();Params.TraceOption=ESuggestProjVelocityTraceOption::DoNotTrace;
    if (!(bSharedOnly && SharedTarget==Target) && UGameplayStatics::SuggestProjectileVelocity(Params,Velocity)
        && IsPathClear(Target,Start,End,Velocity,GetArrowGravity())) return 1;
    const float Distance=FVector::Dist2D(GetOwner()->GetActorLocation(),End);
    if (!bEnableArc || !ArcMontage || Distance<MinArcDistance || Distance>MaxArcDistance || GetWorld()->GetTimeSeconds()<NextArcTime) return 0;
    return FindArc(Target,End,Velocity) ? 2 : 0;
}
bool UWHArcherArcComponent::HasArcPath(AActor* Target) const
{
    if (!bEnableArc || !ArcMontage || !ArrowClass || !IsValid(Target) || !GetOwner()) return false;
    const float Distance=FVector::Dist2D(GetOwner()->GetActorLocation(),GetShotAimLocation(Target));
    FVector Velocity;
    return Distance>=MinArcDistance && Distance<=MaxArcDistance && FindArc(Target,GetShotAimLocation(Target),Velocity);
}
void UWHArcherArcComponent::RememberVisibleTarget(AActor* Target)
{
    if (!IsValid(Target) || !GetWorld()) return;
    LastVisibleTarget=Target;LastVisibleTime=GetWorld()->GetTimeSeconds();bSharedOnly=false;
}
bool UWHArcherArcComponent::CanKeepOccludedTarget(AActor* Target) const
{
    if (!IsValid(Target) || !GetOwner()) return false;
    if (bSharedOnly && SharedTarget==Target)
        return bEnableSharedSight && GetWorld()->GetTimeSeconds()-SharedTime<=FMath::Max(0.f,SharedSightMemory)
            && FVector::Dist2D(GetOwner()->GetActorLocation(),SharedLocation)<=MaxArcDistance;
    if (!bEnableArc || LastVisibleTarget!=Target) return false;
    if (FVector::Dist2D(GetOwner()->GetActorLocation(),Target->GetActorLocation())>MaxArcDistance) return false;
    // 이미 발견한 상대는 낮은 벽 뒤에서도 사격 경로가 있으면 유지한다.
    // 쿨타임 때문에 시야를 잃은 것으로 처리하지 않고, 경로까지 막혔을 때만 기억 시간을 적용한다.
    // 활을 들고 내리는 동안 발사점도 움직이므로 진행 중인 곡사는 유지한다.
    // 실제 발사 순간의 천장·장애물 검사는 ReleaseArrow에서 다시 한다.
    return (bArcActive && ArcTarget==Target) || HasArcPath(Target)
        || GetWorld()->GetTimeSeconds()-LastVisibleTime<=SightMemorySeconds;
}
void UWHArcherArcComponent::SetAiming(bool Value)
{
    if (auto* P=FindFProperty<FBoolProperty>(GetOwner()->GetClass(),TEXT("bIsAiming"))) P->SetPropertyValue_InContainer(GetOwner(),Value);
}
bool UWHArcherArcComponent::BeginArc(AActor* Target) { return BeginArcAt(Target,0.f); }
bool UWHArcherArcComponent::BeginArcAt(AActor* Target,float StartPosition)
{
    auto* M=Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!M || !M->HasAuthority() || M->IsDead() || bArcActive || ChooseShot(Target)!=2) return false;
    auto* Anim=M->GetMesh()->GetAnimInstance();if (!Anim) return false;
    ArcTarget=Target;bLocked=false;bReleased=false;bArcActive=true;
    if (auto* P=FindFProperty<FObjectProperty>(M->GetClass(),TEXT("AttackTarget"))) P->SetObjectPropertyValue_InContainer(M,Target);
    M->GetCharacterMovement()->StopMovementImmediately();
    const FVector D=GetShotAimLocation(Target)-M->GetActorLocation();M->SetActorRotation(FRotator(0,D.Rotation().Yaw,0));
    MulticastArc(true,StartPosition);
    if (!Anim->Montage_IsActive(ArcMontage)) { bArcActive=false;return false; }
    NextArcTime=GetWorld()->GetTimeSeconds()+ArcCooldown;return true;
}
void UWHArcherArcComponent::MulticastArc_Implementation(bool bStart,float StartPosition)
{
    auto* M=Cast<AWHMonsterCharacterBase>(GetOwner());auto* A=M ? M->GetMesh()->GetAnimInstance() : nullptr;
    if (!A || !ArcMontage) return;
    SetAiming(bStart);
    if (bStart) A->Montage_Play(ArcMontage,1.f,EMontagePlayReturnType::MontageLength,StartPosition);
    else { M->EndReplicatedDistanceAim(ArcMontage);A->Montage_Stop(.15f,ArcMontage); }
}
void UWHArcherArcComponent::LockAim()
{
    if (!GetOwner()->HasAuthority() || !bArcActive || !ArcTarget.IsValid() || bLocked) return;
    LockedAim=GetShotAimLocation(ArcTarget.Get())+FMath::VRand()*FMath::Max(0.f,AimSpread);
    bLocked=true;SetAiming(false);
}
void UWHArcherArcComponent::ReleaseArrow()
{
    auto* M=Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!M || !M->HasAuthority() || M->IsDead() || !bArcActive || bReleased) return;
    if (!bLocked) LockAim();
    FVector Velocity;if (!bLocked || !FindArc(ArcTarget.Get(),LockedAim,Velocity)) return;
    // 발사 순간 달라진 활 위치에서 다시 계산. 기존 화살 BP가 충돌과 피해를 그대로 처리한다.
    const FTransform Transform(Velocity.Rotation(),FindSpawnPoint()->GetComponentLocation());
    auto* Arrow=GetWorld()->SpawnActorDeferred<AActor>(ArrowClass,Transform,M,M,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Arrow) return;
    Arrow->FinishSpawning(Transform);
    auto* Move=Arrow->FindComponentByClass<UProjectileMovementComponent>();
    if (!Move) { Arrow->Destroy();return; }
    Move->InitialSpeed=Velocity.Size();Move->MaxSpeed=0.f;Move->Velocity=Velocity;Move->UpdateComponentVelocity();
    if (auto* Flight=Arrow->FindComponentByClass<UWHArcherArcFlightComponent>()) Flight->SetLaunchVelocity(Velocity);
    if (auto* Shape=Cast<UPrimitiveComponent>(Arrow->GetRootComponent())) Shape->IgnoreActorWhenMoving(M,true);
    bReleased=true;
}

UWHArcherArcFlightComponent::UWHArcherArcFlightComponent() { SetIsReplicatedByDefault(true); }
void UWHArcherArcFlightComponent::SetLaunchVelocity(const FVector& Velocity)
{
    if (!GetOwner()->HasAuthority()) return;
    LaunchVelocity=Velocity;ApplyLaunchVelocity();GetOwner()->ForceNetUpdate();
}
void UWHArcherArcFlightComponent::ApplyLaunchVelocity()
{
    if (LaunchVelocity.IsNearlyZero()) return;
    if (auto* Move=GetOwner()->FindComponentByClass<UProjectileMovementComponent>())
    {
        Move->InitialSpeed=LaunchVelocity.Size();Move->MaxSpeed=0.f;Move->Velocity=LaunchVelocity;Move->UpdateComponentVelocity();
    }
}
void UWHArcherArcFlightComponent::BeginPlay() { Super::BeginPlay();ApplyLaunchVelocity(); }
void UWHArcherArcFlightComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(UWHArcherArcFlightComponent,LaunchVelocity);
}
void UWHArcherArcComponent::CancelArc()
{
    if (!bArcActive) return;
    bArcActive=false;SetAiming(false);MulticastArc(false);ArcTarget.Reset();
}
void UWHArcherArcComponent::TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Function)
{
    Super::TickComponent(Dt,Type,Function);
    auto* M=Cast<AWHMonsterCharacterBase>(GetOwner());if (!M || !M->HasAuthority()) return;
    auto* AI=Cast<AAIController>(M->GetController());auto* BB=AI ? AI->GetBlackboardComponent() : nullptr;
    auto* Target=BB ? Cast<AActor>(BB->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
    if (IsValid(Target) && AI->GetPerceptionComponent())
    {
        TArray<AActor*> Seen;
        AI->GetPerceptionComponent()->GetCurrentlyPerceivedActors(UAISense_Sight::StaticClass(),Seen);
        const float SightLimit=FMath::Max(M->GetMonsterSightRadius(),M->GetMonsterLoseSightRadius());
        if (Seen.Contains(Target) && FVector::DistSquared(M->GetActorLocation(),Target->GetActorLocation())<=FMath::Square(SightLimit)
            && AI->LineOfSightTo(Target)) RememberVisibleTarget(Target);
    }
    if (bArcActive)
    {
        auto* Anim=M->GetMesh()->GetAnimInstance();
        if (M->IsDead() || !ArcTarget.IsValid() || !Anim || !Anim->Montage_IsActive(ArcMontage)) CancelArc();
    }
}
void UWHArcherArcComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (GetOwner() && GetOwner()->HasAuthority()) CancelArc();
    Super::EndPlay(Reason);
}
void UWHAnimNotify_ArcherArcShot::Notify(USkeletalMeshComponent* Mesh,UAnimSequenceBase*,const FAnimNotifyEventReference&)
{
    auto* C=Mesh && Mesh->GetOwner() ? Mesh->GetOwner()->FindComponentByClass<UWHArcherArcComponent>() : nullptr;
    if (C) { if (bRelease) C->ReleaseArrow();else C->LockAim(); }
}
bool UWHArcherArcComponent::PrepareArcMontage(UAnimMontage* Montage,UAnimSequence* Load,UAnimSequence* Aim,UAnimSequence* Fire)
{
#if WITH_EDITOR
    if (!Montage || !Load || !Aim || !Fire || Montage->SlotAnimTracks.Num()!=1 || Montage->SlotAnimTracks[0].AnimTrack.AnimSegments.Num()!=3) return false;
    Montage->Modify();UAnimSequence* Clips[]={Load,Aim,Fire};auto& Segments=Montage->SlotAnimTracks[0].AnimTrack.AnimSegments;
    const float OldLoadEnd=Segments[0].AnimEndTime;
    const float Extra=Load->GetPlayLength()-OldLoadEnd;
    TArray<float> Times,Durations,SectionTimes;
    for (const auto& E:Montage->Notifies) { Times.Add(E.GetTime());Durations.Add(E.GetDuration()); }
    for (const auto& S:Montage->CompositeSections) SectionTimes.Add(S.GetTime());
    for (int32 I=0;I<3;++I) { Segments[I].SetAnimReference(Clips[I]);if(I>0) Segments[I].StartPos+=Extra; }
    Segments[0].AnimEndTime=Load->GetPlayLength();
    Montage->SetCompositeLength(Montage->GetPlayLength()+Extra);
    for (int32 I=0;I<Montage->CompositeSections.Num();++I)
        Montage->CompositeSections[I].Link(Montage,SectionTimes[I]+(I>0 ? Extra : 0.f));
    for (int32 I=0;I<Montage->Notifies.Num();++I)
    {
        auto& E=Montage->Notifies[I];const float T=Times[I]+(Times[I]>=OldLoadEnd ? Extra : 0.f);
        E.Link(Montage,T);E.SetDuration(Durations[I]);E.EndLink.Link(Montage,T+Durations[I]);
    }
    for (auto& E:Montage->Notifies)
        if (E.NotifyName==TEXT("LockArrowAim") || E.NotifyName==TEXT("FireArrow"))
        {
            auto* N=NewObject<UWHAnimNotify_ArcherArcShot>(Montage,NAME_None,RF_Transactional);
            N->bRelease=E.NotifyName==TEXT("FireArrow");E.Notify=N;E.NotifyName=N->bRelease ? TEXT("WH Arc Fire") : TEXT("WH Arc Lock");
        }
    Montage->RefreshCacheData();Montage->MarkPackageDirty();return true;
#else
    return false;
#endif
}


FVector UWHArcherArcComponent::GetShotAimLocation(AActor* Target) const
{
    return bSharedOnly && SharedTarget==Target ? SharedLocation : (IsValid(Target) ? Target->GetActorLocation() : FVector::ZeroVector);
}
AActor* UWHArcherArcComponent::FindSharedSightTarget()
{
    if (!GetOwner() || !GetOwner()->HasAuthority()) return nullptr;
    if (!bEnableSharedSight) { bSharedOnly=false;SharedTarget.Reset();return nullptr; }
    const double Now=GetWorld()->GetTimeSeconds();
    if (Now>=NextShareScan)
    {
        NextShareScan=Now+.25;
        AActor* Best=nullptr;double BestDistance=TNumericLimits<double>::Max();
        for (TActorIterator<AWHMonsterCharacterBase> It(GetWorld());It;++It)
        {
            auto* Other=*It;
            if (Other==GetOwner() || Other->IsDead() || FVector::DistSquared(Other->GetActorLocation(),GetOwner()->GetActorLocation())>FMath::Square(SharedSightRadius)) continue;
            // 고블린 계열끼리만 공유. 보스와 다른 몬스터가 가진 타깃은 전달하지 않는다.
            if (!AWHMonsterAIController::IsSharedSightMember(Other)) continue;
            auto* AI=Cast<AAIController>(Other->GetController());auto* Sense=AI ? AI->GetPerceptionComponent() : nullptr;
            if (!Sense) continue;
            TArray<AActor*> Seen;Sense->GetCurrentlyPerceivedActors(UAISense_Sight::StaticClass(),Seen);
            for (auto* Candidate:Seen)
            {
                auto* Pawn=Cast<APawn>(Candidate);
                if (!Pawn || !Pawn->IsPlayerControlled() || !AI->LineOfSightTo(Pawn)) continue;
                const float SightLimit=FMath::Max(Other->GetMonsterSightRadius(),Other->GetMonsterLoseSightRadius());
                if (FVector::DistSquared(Other->GetActorLocation(),Pawn->GetActorLocation())>FMath::Square(SightLimit)) continue;
                auto* ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);
                if (ASC && ASC->HasMatchingGameplayTag(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")))) continue;
                const double D=FVector::DistSquared(GetOwner()->GetActorLocation(),Pawn->GetActorLocation());
                if (D<FMath::Square(MaxArcDistance) && D<BestDistance) { Best=Pawn;BestDistance=D; }
            }
        }
        if (Best) { SharedTarget=Best;SharedLocation=Best->GetActorLocation();SharedTime=Now; }
    }
    if (!SharedTarget.IsValid() || Now-SharedTime>FMath::Max(0.f,SharedSightMemory)) return nullptr;
    // 본인이 이미 보는 상대가 있으면 개인 시야를 우선한다.
    auto* Pawn=Cast<APawn>(GetOwner());auto* AI=Pawn ? Cast<AAIController>(Pawn->GetController()) : nullptr;
    TArray<AActor*> DirectlySeen;
    if (AI && AI->GetPerceptionComponent())
        AI->GetPerceptionComponent()->GetCurrentlyPerceivedActors(UAISense_Sight::StaticClass(),DirectlySeen);
    const auto* Monster=Cast<AWHMonsterCharacterBase>(GetOwner());
    const float SightLimit=Monster ? FMath::Max(Monster->GetMonsterSightRadius(),Monster->GetMonsterLoseSightRadius()) : 0.f;
    // 시선 검사만으로는 거리 밖·시야각 밖도 보이는 것으로 취급된다.
    // 공유 기억 중 직접 재발견하지 않았다면 마지막 전달 좌표만 사용한다.
    if (AI && DirectlySeen.Contains(SharedTarget.Get())
        && FVector::DistSquared(GetOwner()->GetActorLocation(),SharedTarget->GetActorLocation())<=FMath::Square(SightLimit)
        && AI->LineOfSightTo(SharedTarget.Get())) RememberVisibleTarget(SharedTarget.Get());
    else bSharedOnly=true;
    return SharedTarget.Get();
}
void UWHArcherArcComponent::StopDirectAim(UAnimMontage* DirectMontage)
{
    if (GetOwner()->HasAuthority()) MulticastStopDirect(DirectMontage);
}
void UWHArcherArcComponent::MulticastStopDirect_Implementation(UAnimMontage* Montage)
{
    auto* M=Cast<AWHMonsterCharacterBase>(GetOwner());if (!M || !Montage) return;
    M->EndReplicatedDistanceAim(Montage);
    if (auto* Anim=M->GetMesh()->GetAnimInstance()) Anim->Montage_Stop(.18f,Montage);
    SetAiming(false);
}
bool UWHArcherArcComponent::SwitchDirectToArc(AActor* Target,UAnimMontage* DirectMontage)
{
    auto* M=Cast<AWHMonsterCharacterBase>(GetOwner());auto* Anim=M ? M->GetMesh()->GetAnimInstance() : nullptr;
    if (!Anim || !DirectMontage || !ArcMontage || ChooseShot(Target)!=2) return false;
    float Start=0.f;
    // 장전은 반복하지 않고 두 몽타주의 조준 구간 비율을 이어받는다. 끝 20%는 남겨 전환 직후 발사를 막는다.
    if (DirectMontage->SlotAnimTracks.Num() && ArcMontage->SlotAnimTracks.Num())
    {
        const auto& D=DirectMontage->SlotAnimTracks[0].AnimTrack.AnimSegments;
        const auto& A=ArcMontage->SlotAnimTracks[0].AnimTrack.AnimSegments;
        if (D.Num()>=3 && A.Num()>=3 && Anim->Montage_GetPosition(DirectMontage)>=D[1].StartPos)
        {
            const float Ratio=FMath::Clamp((Anim->Montage_GetPosition(DirectMontage)-D[1].StartPos)/FMath::Max(.01f,D[2].StartPos-D[1].StartPos),0.f,.8f);
            Start=FMath::Lerp(A[1].StartPos,A[2].StartPos,Ratio);
        }
    }
    StopDirectAim(DirectMontage);
    return BeginArcAt(Target,Start);
}
