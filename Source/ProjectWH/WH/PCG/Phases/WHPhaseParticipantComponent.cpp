#include "WHPhaseParticipantComponent.h"

#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"
#include "WHRoomPhaseComponent.h"

UWHPhaseParticipantComponent::UWHPhaseParticipantComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
    SetIsReplicatedByDefault(true);
}

void UWHPhaseParticipantComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHPhaseParticipantComponent, RoomPhase);
}

UWHRoomPhaseComponent* UWHPhaseParticipantComponent::FindRoomPhase(AActor* Actor)
{
    const UWHPhaseParticipantComponent* Context = IsValid(Actor)
        ? Actor->FindComponentByClass<UWHPhaseParticipantComponent>() : nullptr;
    return Context && IsValid(Context->RoomPhase) ? Context->RoomPhase.Get() : nullptr;
}

bool UWHPhaseParticipantComponent::BindActorToPhase(AActor* Actor, UWHRoomPhaseComponent* Phase)
{
    if (!IsValid(Actor) || !Actor->HasAuthority() || !IsValid(Phase)
        || Actor->GetWorld() != Phase->GetWorld()) return false;
    UWHPhaseParticipantComponent* Context = Actor->FindComponentByClass<UWHPhaseParticipantComponent>();
    if (Context && IsValid(Context->RoomPhase) && Context->RoomPhase != Phase)
    {
        UE_LOG(LogTemp, Error, TEXT("[페이즈 소속] %s는 이미 다른 방과 연결되어 있습니다."), *GetNameSafe(Actor));
        return false;
    }
    if (!Context)
    {
        Context = NewObject<UWHPhaseParticipantComponent>(Actor);
        Actor->AddInstanceComponent(Context);
        Context->RegisterComponent();
    }
    Context->RoomPhase = Phase;
    Actor->ForceNetUpdate();
    return true;
}
