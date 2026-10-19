#include "WHPhaseHealthTargetComponent.h"

#include "Components/ChildActorComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"
#include "WHRoomPhaseComponent.h"
#include "WHPhaseParticipantComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "WH/PCG/WHRoomComponent.h"

UWHPhaseHealthTargetComponent::UWHPhaseHealthTargetComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void UWHPhaseHealthTargetComponent::BeginPlay()
{
    Super::BeginPlay();
    AActor* Owner = GetOwner();
    if (!Owner || !Owner->HasAuthority()) return;
    RoomComponent = Owner->FindComponentByClass<UWHRoomComponent>();
    PhaseComponent = Owner->FindComponentByClass<UWHRoomPhaseComponent>();
    if (!RoomComponent.IsValid() || !PhaseComponent.IsValid())
    {
        UE_LOG(LogTemp, Error, TEXT("[페이즈 체력 대상] %s: 방과 페이즈 컴포넌트가 필요합니다."), *GetNameSafe(Owner));
        return;
    }
    RoomComponent->OnRoomStateChanged.AddUObject(this, &ThisClass::HandleRoomStateChanged);
    HandleRoomStateChanged(RoomComponent.Get());
}

void UWHPhaseHealthTargetComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(BindTimerHandle);
    if (RoomComponent.IsValid()) RoomComponent->OnRoomStateChanged.RemoveAll(this);
    // 생성한 대상은 방에 등록되어 있으며 방의 기존 수명 주기에서 정리된다.
    Super::EndPlay(EndPlayReason);
}

void UWHPhaseHealthTargetComponent::HandleRoomStateChanged(UWHRoomComponent* Room)
{
    if (Room != RoomComponent.Get()) return;
    if (Room->GetRoomState() != EWHRoomStateType::Active)
    {
        GetWorld()->GetTimerManager().ClearTimer(BindTimerHandle);
        return;
    }
    if (!PhaseComponent.IsValid()
        || (!PhaseComponent->UsesHealthTransitions() && !PhaseComponent->UsesSignalTransitions())) return;
    BindingStartedAt = GetWorld()->GetTimeSeconds();
    // 등록형은 방 시작 알림 이후 실행되는 클리어 규칙의 보스 생성도 기다린다.
    GetWorld()->GetTimerManager().SetTimer(BindTimerHandle, this, &ThisClass::TryBindTarget, 0.1f, true);
    TryBindTarget();
}

AActor* UWHPhaseHealthTargetComponent::ResolveTarget()
{
    if (IsValid(TargetActorOverride)) return TargetActorOverride;
    TArray<AActor*> Candidates;
    if (TargetSource == EWHPhaseHealthTargetSourceType::SpawnActor)
    {
        if (bSpawnAttempted) return SpawnedTarget.Get();
        bSpawnAttempted = true;
        TArray<USceneComponent*> Components;
        GetOwner()->GetComponents<USceneComponent>(Components);
        TArray<USceneComponent*> Points;
        for (USceneComponent* Component : Components)
        {
            if (!SpawnPointComponentTag.IsNone() && Component->ComponentHasTag(SpawnPointComponentTag)) Points.Add(Component);
        }
        if (!TargetClass || Points.Num() != 1)
        {
            UE_LOG(LogTemp, Error, TEXT("[페이즈 체력 대상] %s: Target Class와 %s 태그의 생성 지점 정확히 하나가 필요합니다."),
                *GetNameSafe(GetOwner()), *SpawnPointComponentTag.ToString());
            bConfigurationFailed = true;
            return nullptr;
        }
        const FTransform SpawnTransform(Points[0]->GetComponentRotation(), Points[0]->GetComponentLocation());
        AActor* Target = GetWorld()->SpawnActorDeferred<AActor>(TargetClass, SpawnTransform, GetOwner(), nullptr,
            ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding);
        SpawnedTarget = Target;
        if (!IsValid(Target))
        {
            UE_LOG(LogTemp, Error, TEXT("[페이즈 체력 대상] %s: 대상 생성 실패. 생성 지점의 충돌과 클래스를 확인하세요."), *GetNameSafe(GetOwner()));
            bConfigurationFailed = true;
            return nullptr;
        }
        // PossessedBy와 AI 초기화 이전에 방 참조를 준비한다. Owner는 빙의 시 바뀔 수 있다.
        if (!UWHPhaseParticipantComponent::BindActorToPhase(Target, PhaseComponent.Get()))
        {
            Target->Destroy();
            bConfigurationFailed = true;
            return nullptr;
        }
        Target->SetReplicates(true);
        Target->FinishSpawning(SpawnTransform);
        if (!IsValid(Target)) return nullptr;
        if (APawn* Pawn = Cast<APawn>(Target)) Pawn->SpawnDefaultController();
        if (Target->IsA<AWHMonsterCharacterBase>()) RoomComponent->RegisterRoomMonster(Target);
        else RoomComponent->AddRoomActor(Target);
        return Target;
    }
    if (TargetSource == EWHPhaseHealthTargetSourceType::TaggedChildActor)
    {
        if (TargetComponentTag.IsNone())
        {
            bConfigurationFailed = true;
            UE_LOG(LogTemp, Error, TEXT("[페이즈 체력 대상] %s: Target Component Tag가 비어 있습니다."), *GetNameSafe(GetOwner()));
            return nullptr;
        }
        TArray<UChildActorComponent*> Children;
        GetOwner()->GetComponents<UChildActorComponent>(Children);
        for (UChildActorComponent* Child : Children)
        {
            AActor* Target = Child->GetChildActor();
            if (Child->ComponentHasTag(TargetComponentTag) && IsValid(Target)
                && (!TargetClass || Target->IsA(TargetClass))) Candidates.AddUnique(Target);
        }
    }
    else
    {
        if (!TargetClass && TargetActorTag.IsNone())
        {
            bConfigurationFailed = true;
            UE_LOG(LogTemp, Error, TEXT("[페이즈 체력 대상] %s: 등록형은 Target Class 또는 Target Actor Tag가 필요합니다."), *GetNameSafe(GetOwner()));
            return nullptr;
        }
        for (AActor* Target : RoomComponent->GetLivingRoomMonsters())
        {
            if (IsValid(Target) && (!TargetClass || Target->IsA(TargetClass))
                && (TargetActorTag.IsNone() || Target->ActorHasTag(TargetActorTag))) Candidates.AddUnique(Target);
        }
    }
    if (Candidates.Num() > 1)
    {
        bConfigurationFailed = true;
        UE_LOG(LogTemp, Error, TEXT("[페이즈 체력 대상] %s: 후보가 %d개입니다. 클래스 또는 태그로 대상 하나를 지정하세요."),
            *GetNameSafe(GetOwner()), Candidates.Num());
    }
    return Candidates.Num() == 1 ? Candidates[0] : nullptr;
}

void UWHPhaseHealthTargetComponent::TryBindTarget()
{
    if (!GetOwner() || !GetOwner()->HasAuthority() || !RoomComponent.IsValid() || !PhaseComponent.IsValid()
        || RoomComponent->GetRoomState() != EWHRoomStateType::Active
        || PhaseComponent->GetCurrentPhase() == EWHRoomPhaseType::Finished)
    {
        GetWorld()->GetTimerManager().ClearTimer(BindTimerHandle);
        return;
    }
    // 외부에서 명시적으로 연결한 대상이 있으면 바꾸거나 추가 생성하지 않는다.
    if (IsValid(PhaseComponent->GetHealthTarget()))
    {
        GetWorld()->GetTimerManager().ClearTimer(BindTimerHandle);
        return;
    }
    AActor* Target = ResolveTarget();
    if (IsValid(Target) && PhaseComponent->BindHealthTarget(Target))
    {
        UE_LOG(LogTemp, Log, TEXT("[페이즈 체력 대상] %s: %s 연결 완료."), *GetNameSafe(GetOwner()), *GetNameSafe(Target));
        GetWorld()->GetTimerManager().ClearTimer(BindTimerHandle);
        return;
    }
    if (bConfigurationFailed || GetWorld()->GetTimeSeconds() - BindingStartedAt >= 10.0)
    {
        if (!bConfigurationFailed)
        {
            UE_LOG(LogTemp, Error, TEXT("[페이즈 체력 대상] %s: 10초 안에 대상의 GAS Health/MaxHealth를 연결하지 못했습니다."), *GetNameSafe(GetOwner()));
        }
        GetWorld()->GetTimerManager().ClearTimer(BindTimerHandle);
    }
}
