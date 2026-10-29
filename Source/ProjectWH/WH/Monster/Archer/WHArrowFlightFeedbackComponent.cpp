#include "WHArrowFlightFeedbackComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"

UWHArrowFlightFeedbackComponent::UWHArrowFlightFeedbackComponent()
{
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.TickGroup=TG_PostPhysics;
}

void UWHArrowFlightFeedbackComponent::BeginPlay()
{
    Super::BeginPlay();
    AActor* Arrow=GetOwner();
    if (!Arrow || Arrow->GetNetMode()==NM_DedicatedServer) { SetComponentTickEnabled(false);return; }
    Movement=Arrow->FindComponentByClass<UProjectileMovementComponent>();
    if (Movement) Movement->OnProjectileStop.AddDynamic(this,&UWHArrowFlightFeedbackComponent::OnArrowStopped);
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
    FlightAge+=DeltaTime;
    // 곡사는 생성 직후에 속도를 전달하므로 첫 프레임의 0 속도만 보고 끄지 않는다.
    if (FlightAge>0.05f && (!Movement || !Movement->UpdatedComponent || !Movement->IsActive() || Movement->Velocity.IsNearlyZero(1.f))) StopTrail();
}

void UWHArrowFlightFeedbackComponent::OnArrowStopped(const FHitResult& Hit) { StopTrail(); }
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
    SetComponentTickEnabled(false);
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
