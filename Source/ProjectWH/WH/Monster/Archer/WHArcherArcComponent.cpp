#include "WHArcherArcComponent.h"
#include "AIController.h"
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
    const FVector Start=FindSpawnPoint()->GetComponentLocation(),End=Target->GetActorLocation();
    const auto* Move=ArrowTemplate<UProjectileMovementComponent>(ArrowClass);
    FVector Velocity;
    // 기존 직사의 속도·중력을 사용해 낮은 포물선부터 검사한다.
    UGameplayStatics::FSuggestProjectileVelocityParameters Params(this,Start,End,Move ? Move->InitialSpeed : 3000.f);
    Params.OverrideGravityZ=GetArrowGravity();Params.TraceOption=ESuggestProjVelocityTraceOption::DoNotTrace;
    if (UGameplayStatics::SuggestProjectileVelocity(Params,Velocity)
        && IsPathClear(Target,Start,End,Velocity,GetArrowGravity())) return 1;
    const float Distance=FVector::Dist2D(GetOwner()->GetActorLocation(),End);
    if (!bEnableArc || !ArcMontage || Distance<MinArcDistance || Distance>MaxArcDistance || GetWorld()->GetTimeSeconds()<NextArcTime) return 0;
    return FindArc(Target,End,Velocity) ? 2 : 0;
}
bool UWHArcherArcComponent::CanKeepOccludedTarget(AActor* Target) const
{
    return bEnableArc && IsValid(Target) && LastVisibleTarget==Target
        && ((bArcActive && ArcTarget==Target)
            || (GetWorld()->GetTimeSeconds()-LastVisibleTime<=SightMemorySeconds && ChooseShot(Target)==2));
}
void UWHArcherArcComponent::SetAiming(bool Value)
{
    if (auto* P=FindFProperty<FBoolProperty>(GetOwner()->GetClass(),TEXT("bIsAiming"))) P->SetPropertyValue_InContainer(GetOwner(),Value);
}
bool UWHArcherArcComponent::BeginArc(AActor* Target)
{
    auto* M=Cast<AWHMonsterCharacterBase>(GetOwner());
    if (!M || !M->HasAuthority() || M->IsDead() || bArcActive || ChooseShot(Target)!=2) return false;
    auto* Anim=M->GetMesh()->GetAnimInstance();if (!Anim) return false;
    ArcTarget=Target;bLocked=false;bReleased=false;bArcActive=true;
    if (auto* P=FindFProperty<FObjectProperty>(M->GetClass(),TEXT("AttackTarget"))) P->SetObjectPropertyValue_InContainer(M,Target);
    M->GetCharacterMovement()->StopMovementImmediately();
    const FVector D=Target->GetActorLocation()-M->GetActorLocation();M->SetActorRotation(FRotator(0,D.Rotation().Yaw,0));
    MulticastArc(true);
    if (!Anim->Montage_IsActive(ArcMontage)) { bArcActive=false;return false; }
    NextArcTime=GetWorld()->GetTimeSeconds()+ArcCooldown;return true;
}
void UWHArcherArcComponent::MulticastArc_Implementation(bool bStart)
{
    auto* M=Cast<AWHMonsterCharacterBase>(GetOwner());auto* A=M ? M->GetMesh()->GetAnimInstance() : nullptr;
    if (!A || !ArcMontage) return;
    SetAiming(bStart);
    if (bStart) A->Montage_Play(ArcMontage);
    else { M->EndReplicatedDistanceAim(ArcMontage);A->Montage_Stop(.15f,ArcMontage); }
}
void UWHArcherArcComponent::LockAim()
{
    if (!GetOwner()->HasAuthority() || !bArcActive || !ArcTarget.IsValid() || bLocked) return;
    LockedAim=ArcTarget->GetActorLocation()+FMath::VRand()*FMath::Max(0.f,AimSpread);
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
    if (IsValid(Target) && AI->LineOfSightTo(Target)) { LastVisibleTarget=Target;LastVisibleTime=GetWorld()->GetTimeSeconds(); }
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

