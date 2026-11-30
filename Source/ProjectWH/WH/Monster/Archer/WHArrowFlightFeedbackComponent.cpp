#include "WHArrowFlightFeedbackComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/Actor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Math/RotationMatrix.h"
#include "Net/UnrealNetwork.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"

UWHArrowFlightFeedbackComponent::UWHArrowFlightFeedbackComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.TickGroup=TG_PostPhysics;
}

void UWHArrowFlightFeedbackComponent::BeginPlay()
{
    Super::BeginPlay();
    AActor* Arrow=GetOwner();
    if (!Arrow) return;
    Movement=Arrow->FindComponentByClass<UProjectileMovementComponent>();
    if (Movement) Movement->OnProjectileStop.AddDynamic(this,&UWHArrowFlightFeedbackComponent::OnArrowStopped);
    if (Arrow->GetNetMode()==NM_DedicatedServer) return;
    // 실제 발사 성공 이벤트인 화살 생성 시점에만 재생. 몽타주 쪽에는 발사음을 중복으로 넣지 않는다.
    if (ReleaseSound) UGameplayStatics::PlaySoundAtLocation(this,ReleaseSound,Arrow->GetActorLocation(),ReleaseVolume,1.f,0.f,SoundAttenuation);
    if (TrailSystem && Arrow->GetRootComponent())
    {
        Trail=UNiagaraFunctionLibrary::SpawnSystemAttached(TrailSystem,Arrow->GetRootComponent(),NAME_None,FVector::ZeroVector,FRotator::ZeroRotator,EAttachLocation::KeepRelativeOffset,true,false,ENCPoolMethod::None,false);
        if (Trail)
        {
            Trail->SetVariableLinearColor(TEXT("User.RibbonColor"),TrailColor);
            Trail->SetVariableFloat(TEXT("User.RibbonColorBoost"),1.f);
            Trail->SetVariableFloat(TEXT("User.RibbonWidth"),TrailWidth);
            Trail->SetVariableFloat(TEXT("User.RibbonLifeTime"),TrailLifetime);
            Trail->SetVariableFloat(TEXT("User.RibbonOpacity"),TrailOpacity);
            Trail->Activate(true);
        }
    }
}

void UWHArrowFlightFeedbackComponent::TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime,TickType,ThisTickFunction);
    AActor* Arrow=GetOwner();
    if (bDropping)
    {
        if (Arrow->HasAuthority()) DropAfterImpact(DeltaTime);
        return;
    }
    FlightAge+=DeltaTime;
    // 곡사는 생성 직후에 속도를 전달하므로 첫 프레임의 0 속도만 보고 끄지 않는다.
    const bool bFlying=Movement && Movement->UpdatedComponent && Movement->IsActive() && !Movement->Velocity.IsNearlyZero(1.f);
    if (bFlying && !bStoppedOnHit) { bWasFlying=true; FlightVelocity=Movement->Velocity; return; }
    if (!bStoppedOnHit && !(bWasFlying && FlightAge>.05f)) return;
    StopTrail();
    if (!Arrow->HasAuthority()) return;

    // Run after the BP impact handler, which may attach the arrow and award damage.
    Arrow->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    Arrow->SetReplicateMovement(true);
    bDropping=true;
    OnRep_Dropping();
    const FVector Incoming=FlightVelocity.GetSafeNormal(UE_SMALL_NUMBER,Arrow->GetActorForwardVector());
    const FVector Normal=ImpactNormal.GetSafeNormal(UE_SMALL_NUMBER,-Incoming);
    const float Incidence=FMath::Clamp(float(-(Incoming|Normal)),0.f,1.f);
    const FVector Tangent=Incoming-Normal*(Incoming|Normal);
    const float Speed=FMath::Clamp(float(FlightVelocity.Size()),800.f,4000.f);
    const FVector Side=FVector::CrossProduct(FVector::UpVector,Incoming).GetSafeNormal();
    // Lose most of the incoming energy. A glancing hit retains more tangential motion.
    DropVelocity=Normal*(Speed*FMath::FRandRange(.035f,.065f)*Incidence)
        + Tangent*(Speed*FMath::FRandRange(.055f,.095f))
        + Side*FMath::FRandRange(-42.f,42.f) + FVector::UpVector*FMath::FRandRange(10.f,55.f);
    SpinAxis=(Arrow->GetActorRightVector()*FMath::FRandRange(.65f,1.f)
        + FVector::UpVector*FMath::FRandRange(-1.f,1.f)).GetSafeNormal();
    SpinRate=FMath::DegreesToRadians(FMath::FRandRange(210.f,610.f)*(FMath::RandBool()?1.f:-1.f));
    if (const auto* Mesh=Arrow->FindComponentByClass<UStaticMeshComponent>())
    {
        MeshCenterOffset=Arrow->GetActorQuat().UnrotateVector(Mesh->Bounds.Origin-Arrow->GetActorLocation());
        const FTransform ActorSpace(Arrow->GetActorQuat().Inverse());
        const FVector Extent=Mesh->CalcBounds(Mesh->GetComponentTransform()*ActorSpace).BoxExtent;
        HalfLength=FMath::Max(1.f,float(Extent.X));
        ShaftRadius=FMath::Clamp(float(Extent.Z),1.f,4.f);
    }
    Arrow->SetNetUpdateFrequency(FMath::Max(30.f,Arrow->GetNetUpdateFrequency()));
    Arrow->ForceNetUpdate();
    DropAfterImpact(DeltaTime);
}

void UWHArrowFlightFeedbackComponent::OnArrowStopped(const FHitResult& Hit)
{
    ImpactNormal=Hit.ImpactNormal;
    bStoppedOnHit=true;
    StopTrail();
}

void UWHArrowFlightFeedbackComponent::OnRep_Dropping()
{
    GetOwner()->SetActorEnableCollision(false);
    if (Movement) Movement->Deactivate();
    StopTrail();
    if (!GetOwner()->HasAuthority()) SetComponentTickEnabled(false);
}

void UWHArrowFlightFeedbackComponent::DropAfterImpact(float DeltaTime)
{
    AActor* Arrow=GetOwner();
    FQuat Rotation=Arrow->GetActorQuat();
    FVector Center=Arrow->GetActorLocation()+Rotation.RotateVector(MeshCenterOffset);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(GoblinArrowLanding),false,Arrow);
    Query.AddIgnoredActor(Arrow->GetInstigator());
    FCollisionObjectQueryParams Objects(ECC_WorldStatic);
    Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    // Substeps keep the shaft ends from stepping through a floor on a long server frame.
    for (float Remaining=DeltaTime; Remaining>UE_SMALL_NUMBER;)
    {
        const float Dt=FMath::Min(Remaining,1.f/60.f);
        Remaining-=Dt;
        if (bSettling)
        {
            SettleTime+=Dt;
            const float Alpha=FMath::SmoothStep(0.f,1.f,SettleTime/.16f);
            Rotation=FQuat::Slerp(ContactRotation,RestRotation,Alpha);
            const float Clearance=ShaftRadius+HalfLength*FMath::Abs(Rotation.GetForwardVector()|FloorNormal);
            Center+=FloorNormal*(Clearance-((Center-FloorPoint)|FloorNormal));
            if (SettleTime>=.16f) {SetComponentTickEnabled(false);break;}
            continue;
        }
        const FVector Gravity(0.,0.,GetWorld()->GetGravityZ());
        FVector Next=Center+DropVelocity*Dt+Gravity*(.5f*Dt*Dt);
        DropVelocity+=Gravity*Dt;
        const FQuat NextRotation=(FQuat(SpinAxis,SpinRate*Dt)*Rotation).GetNormalized();
        TArray<FHitResult> Hits;
        const float Reach=HalfLength+ShaftRadius+2.f;
        GetWorld()->LineTraceMultiByObjectType(Hits,Next+FVector::UpVector*Reach,
            Next-FVector::UpVector*Reach,Objects,Query);
        for (const FHitResult& Hit:Hits)
        {
            if (!Hit.GetComponent() || Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn)!=ECR_Block ||
                Hit.ImpactNormal.Z<.5f || (DropVelocity|Hit.ImpactNormal)>0.f) continue;
            const float Clearance=ShaftRadius+HalfLength*FMath::Abs(NextRotation.GetForwardVector()|Hit.ImpactNormal);
            const float Gap=(Next-Hit.ImpactPoint)|Hit.ImpactNormal;
            if (Gap>Clearance) continue;
            bSettling=true;
            FloorPoint=Hit.ImpactPoint;
            FloorNormal=Hit.ImpactNormal;
            ContactRotation=NextRotation;
            FVector Flat=FVector::VectorPlaneProject(NextRotation.GetForwardVector(),FloorNormal).GetSafeNormal();
            if (Flat.IsNearlyZero()) Flat=FVector::VectorPlaneProject(FlightVelocity,FloorNormal).GetSafeNormal();
            if (Flat.IsNearlyZero()) Flat=FVector::CrossProduct(FloorNormal,FVector::RightVector).GetSafeNormal();
            RestRotation=FRotationMatrix::MakeFromXZ(Flat,FloorNormal).ToQuat();
            Next+=FloorNormal*(Clearance-Gap);
            break;
        }
        Center=Next;
        Rotation=NextRotation;
    }
    Arrow->SetActorLocationAndRotation(Center-Rotation.RotateVector(MeshCenterOffset),Rotation);
    if (!IsComponentTickEnabled()) Arrow->ForceNetUpdate();
}

void UWHArrowFlightFeedbackComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHArrowFlightFeedbackComponent,bDropping);
}
void UWHArrowFlightFeedbackComponent::StopTrail()
{
    if (bTrailStopped) return;
    bTrailStopped=true;
    if (IsValid(Trail))
    {
        // 박힌 화살에서 계속 생성되지 않도록 끄고, 이미 남은 꼬리만 수명대로 사라지게 한다.
        Trail->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
        Trail->Deactivate();
        Trail=nullptr;
    }
}
void UWHArrowFlightFeedbackComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    StopTrail();
    if (Movement) Movement->OnProjectileStop.RemoveDynamic(this,&UWHArrowFlightFeedbackComponent::OnArrowStopped);
    Super::EndPlay(Reason);
}

#if WITH_EDITOR
#include "NiagaraEmitter.h"
#include "UObject/UObjectHash.h"
#endif
bool UWHArrowFlightFeedbackComponent::MakeTrailIndependent(UNiagaraSystem* System)
{
#if WITH_EDITOR
    if (!System) return false;
    // 복제본 안에 이미 들어 있는 모듈은 그대로 두고 원본 이미터 상속만 끊는다.
    // 원본 팩을 커밋하지 않아도 잔상 에셋을 열고 수정할 수 있게 한다.
    System->Modify();
    TArray<UObject*> Objects;
    GetObjectsWithOuter(System,Objects,true);
    for (UObject* Object:Objects)
    {
        if (auto* Emitter=Cast<UNiagaraEmitter>(Object))
        {
            Emitter->Modify();
            Emitter->ForEachVersionData([](FVersionedNiagaraEmitterData& Data){ Data.RemoveParent(); });
        }
    }
    System->MarkPackageDirty();
    return true;
#else
    return false;
#endif
}
