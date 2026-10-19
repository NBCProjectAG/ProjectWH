#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHPhaseParticipantComponent.generated.h"

class UWHRoomPhaseComponent;

// 빙의로 Actor Owner가 바뀌어도 소속 방의 페이즈 참조를 유지한다.
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHPhaseParticipantComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UWHPhaseParticipantComponent();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UFUNCTION(BlueprintPure, Category = "WH|Room|Phase")
    UWHRoomPhaseComponent* GetRoomPhase() const { return RoomPhase; }

    UFUNCTION(BlueprintPure, Category = "WH|Room|Phase", meta = (DefaultToSelf = "Actor"))
    static UWHRoomPhaseComponent* FindRoomPhase(AActor* Actor);

    static bool BindActorToPhase(AActor* Actor, UWHRoomPhaseComponent* Phase);

private:
    UPROPERTY(Replicated)
    TObjectPtr<UWHRoomPhaseComponent> RoomPhase;
};
