#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WH/Monster/Banshee/WHBansheeCursedRain.h"
#include "WHLichRainFinale.generated.h"

UENUM()
enum class ELichRainBeat : uint8 { Rain, Aim, Locked, Fire, Recover };

UCLASS()
class PROJECTWH_API AWHLichRainFinale : public AActor
{
    GENERATED_BODY()
public:
    AWHLichRainFinale();
    float GetMarshSurfaceZ() const;
    bool HasVisibleRain() const;
    bool IsOnMarsh(const FVector& Feet) const;
    bool Start(class UWHLichOrbCast* Source, APawn* Target);
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Props) const override;
    UPROPERTY(Replicated,BlueprintReadOnly) ELichRainBeat Beat=ELichRainBeat::Rain;
private:
    UPROPERTY(Replicated) FVector2D Extent=FVector2D::ZeroVector;
    UPROPERTY(Replicated) double StartTime=-1;
    UPROPERTY(Replicated) float RainSeconds=8.f;
    UPROPERTY(Replicated) FVector_NetQuantize BeamEnd;
    UPROPERTY(Replicated) FVector_NetQuantizeNormal GroundHitNormal = FVector::ZeroVector;
    UPROPERTY() TObjectPtr<class UNiagaraComponent> ContactBurst;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> ContactVolume;
    UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> ContactMotes;
    float ContactStartAge = 0.f;
    float NextContactPulse = 0.f;
    bool bGroundImpactPlayed = false;
    UPROPERTY(Replicated) FVector_NetQuantize FireOrigin;
    UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Drops;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Line;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Charge;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Core;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> MuzzleBurst;
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> JetMouth;
    UPROPERTY() TObjectPtr<class UAnimSequence> BeamCastAnimation;
    UPROPERTY() TObjectPtr<class UNiagaraComponent> Beam;
    UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> RainMID;
    UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> BeamMID;
    UPROPERTY() TObjectPtr<class UWHLichOrbCast> Spell;
    TWeakObjectPtr<APawn> Aim;
    TWeakObjectPtr<class AWHLichMarshHands> MarshHands;
    TMap<TWeakObjectPtr<ACharacter>, float> NextBeamHit;
    TSet<TWeakObjectPtr<ACharacter>> CursedByBeam;
    void ReleaseBeamCurses();
    float BeamWidth=65.f, GroggyTime=4.f;
    float LowerBy=0.f, Lowered=0.f;
    bool bOwnStagger=false, bPlayedBeam=false;
    UPROPERTY(Replicated) int32 StormSeed=0;
    UPROPERTY(Replicated) int32 StormVolley=0;
    UPROPERTY(Replicated) float StormStrikeTime=-1.f;
    UPROPERTY(Replicated) FVector_NetQuantize StormTracked;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> StormInk;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> StormWarnings;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> StormArcs;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> MarshMID;
    UPROPERTY(Replicated) TObjectPtr<ACharacter> StormTarget;
    UPROPERTY() TObjectPtr<class UAudioComponent> TrackedAudio;
    UPROPERTY() TObjectPtr<class UAudioComponent> BeamAudio;
    UPROPERTY() TObjectPtr<class UAudioComponent> BeamFlowAudio;
    UPROPERTY() TObjectPtr<class USoundWave> GatherSound;
    UPROPERTY() TObjectPtr<class USoundWave> ReleaseSound;
    UPROPERTY() TArray<TObjectPtr<class USoundWave>> ThunderSounds;
    UPROPERTY() TObjectPtr<class USoundAttenuation> ThunderAttenuation;
    UPROPERTY() TObjectPtr<class USoundConcurrency> ThunderConcurrency;
    TArray<TWeakObjectPtr<UAudioComponent>> ThunderVoices;
    TWeakObjectPtr<UAudioComponent> DistantRumble;
    UPROPERTY() TArray<TObjectPtr<class USoundWave>> SkyThunderSounds;
    int32 ClosestThunderStrike = INDEX_NONE;
    int32 ThunderVolley = INDEX_NONE;
    uint64 PendingNearThunder = 0;
    int32 DistantStrike = INDEX_NONE;
    void RenderThunder(float Since, int32 Count);
    float ThunderGain = .46f;
    int32 HeardVolley = 0;
    ELichRainBeat HeardBeat = ELichRainBeat::Rain;
    bool bStrikeSpent=false;
    UPROPERTY(Replicated) TArray<FVector_NetQuantize> StormSites;
    uint64 ResolvedStormSites=0;
    TSet<TWeakObjectPtr<ACharacter>> StormVictims;
    uint64 VisibleWarnings=0, VisibleArcs=0;
    int32 VisualVolley=0;
    void PickStormSites();
    FVector StrikeLocation(int32 Index) const;
    void UpdateStorm(float Age,const TArray<ACharacter*>& Players);
    float MarshRadius(float Age) const;
    void RenderStorm(float Age);
    FVector Palm() const;
    void UpdateAuthority(float Age);
    void Render(float Age);
    void ClearHands();
};

UCLASS()
class PROJECTWH_API AWHLichMarshHands : public AWHBansheeCursedRain
{
    GENERATED_BODY()
public:
    virtual bool IsTargetInRange(ACharacter* Target) const override;
protected:
    virtual float WadingSurfaceZ() const override;
    virtual bool AreDropsFalling(float RainAge) const override;
    virtual bool UsesLocalRainVisuals() const override { return false; }
};
