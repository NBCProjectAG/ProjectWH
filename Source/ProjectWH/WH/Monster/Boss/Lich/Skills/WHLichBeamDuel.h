#pragma once

#include "Camera/CameraActor.h"
#include "WHLichBeamDuel.generated.h"

class AWHLichRainFinale;

// Owned by the participating controller so only that client can submit taps.
UCLASS()
class AWHLichBeamDuel : public ACameraActor
{
    GENERATED_BODY()
public:
    AWHLichBeamDuel();
    UPROPERTY(Replicated) TObjectPtr<AWHLichRainFinale> Finale;
    UPROPERTY(Replicated) uint8 Taps = 0;
    static constexpr int32 Required = 35;
    static constexpr float CentimetersPerTap = 3.f;
    int32 ProgressPercent() const
    {
        return 100 * FMath::Min<int32>(Taps, Required) / Required;
    }
    void LockParticipant(ACharacter& Player, APlayerController& Controller);
    UFUNCTION(Server, Reliable) void ServerTap();
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Props) const override;
private:
    TWeakObjectPtr<APlayerController> LockedController;
    TWeakObjectPtr<class UAbilitySystemComponent> LockedAbilities;
    TWeakObjectPtr<class UCharacterMovementComponent> LockedMovement;
    uint8 PreviousMode = 0;
    uint8 PreviousCustomMode = 0;
    void UpdateWallVisibility(APlayerController& Controller, const FVector& Subject, const FVector& Eye);
    TWeakObjectPtr<APlayerController> WallViewOwner;
    TSet<TWeakObjectPtr<UPrimitiveComponent>> HiddenWalls;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> RoomWallPanels;
    bool bCachedRoomPanels = false;
    UPROPERTY() TObjectPtr<class USoundWave> PalmImpactSound;
    bool bPalmImpactPlayed = false;
    double LastTap = -1.;
    float ViewProgress = 0.f;
    uint8 LastCameraTaps = 0;
    float TapImpulse = 0.f;
    float ClickDolly = 0.f;
    double WhiteoutStart=-1.;
    bool bReturnedFromWall=false;
    bool bFollowingBeam=false;
    FTransform FollowStart;
    bool bMouseDown = false;
    UPROPERTY() TObjectPtr<class UInputMappingContext> DuelInput;
    TWeakObjectPtr<AActor> PreviousView;
    TSharedPtr<SWidget> Overlay;
    TSharedPtr<class FDuelHudMask> HudMask;
};
