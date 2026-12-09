#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WH/Monster/Banshee/WHBansheeCursedRain.h"
#include "WHLichRainFinale.generated.h"

UENUM()
enum class ELichRainBeat : uint8 { Rain, Aim, Locked, Fire, Recover, WaitingForTarget };

UCLASS()
class PROJECTWH_API AWHLichRainFinale : public AActor
{
    GENERATED_BODY()
public:
    AWHLichRainFinale();
    float GetMarshSurfaceZ() const;
    bool HasVisibleRain() const;
    static constexpr float HandLiftStart = .24f;
    static constexpr float FirstContactDistance = 245.f;
    static constexpr float BeamArrival = .85f;
    static constexpr float BraceEnd = 1.95f;
    bool HasReleasedCounter() const { return bCounterWon; }
    float DuelShotAge() const;
    float CounterAge() const { return bCounterWon ? FMath::Max(0.f,DuelShotAge()-WinShotAge) : 0.f; }
    static constexpr float BreakthroughTime=.78f;
    static constexpr float BeamFollowStart=.42f;
    static constexpr float BeamImpactTime=BreakthroughTime+.18f;
    static constexpr float CounterEnd=BeamImpactTime+1.45f;
    bool HasCounterWallImpact() const { return !CounterWallNormal.IsNearlyZero() && CounterAge()>=BeamImpactTime+.45f; }
    FVector GetBeamClashPoint() const { return ClashPoint; }
    bool AcceptsDuelInput(const class AWHLichBeamDuel* Sender, const APawn* Player) const;
    void CommitCounterVictory(const class AWHLichBeamDuel* Sender);
    bool IsOnMarsh(const FVector& Feet) const;
    bool Start(class UWHLichOrbCast* Source, APawn* Target, bool bDesperation = false);
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Props) const override;
    UPROPERTY(Replicated,BlueprintReadOnly) ELichRainBeat Beat=ELichRainBeat::Rain;
private:
    UPROPERTY(Replicated) bool bLastStand = false;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SkySeals;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SkyBeams;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SkyRipples;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SkyElectricity;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> StormCeiling;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> StormCeilingMID;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> CloudFlashes;
    void UpdateLastStandMusic();
    UPROPERTY() TObjectPtr<class USoundWave> MusicChoir;
    UPROPERTY() TObjectPtr<class UAudioComponent> Score;
    bool bPlayingChoir = false;
    bool bPalmDucked = false;
    bool bScoreWon = false;
    void RenderSkyBarrage(float Age);
    uint16 VisibleSkyContacts=0;
    bool RenderSkyContact(int32 Slot, const FVector& Ground, float Elapsed);
    friend class AWHLichBeamDuel;
    UPROPERTY(Replicated) TObjectPtr<ACharacter> CounterCaster;
    UPROPERTY(Replicated) FVector_NetQuantize10 ClashPoint;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> CounterBeam;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> ClashFlash;
    UPROPERTY() TArray<TObjectPtr<class UNiagaraComponent>> ClashImpacts;
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> CounterSheath;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> PlayerContactCap;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> LichContactCap;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PalmPulse;
    UPROPERTY(Replicated) uint8 ClashTaps=0;
    uint8 ShownClashTaps=0;
    float LastPressureAge=-1.f;
    float TapPressureOffset=0.f;
    TArray<FVector> StreamVertices;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> ClashWind;
    TArray<FVector> WindPositions;
    TArray<FLinearColor> WindColors;
    void RenderClashWind(const FVector& Hand, const FVector& Contact, float Age);
    float PulseStart=-10.f;
    void RenderCounterStream(const FVector& Hand, const FVector& End, float Age);
    struct FImpactBurst
    {
        FVector Origin=FVector::ZeroVector;
        FQuat Basis=FQuat::Identity;
        float Birth=-100.f;
        float Strength=0.f;
    };
    static constexpr int32 BurstSlots=6;
    FImpactBurst Bursts[BurstSlots];
    int32 NextBurst=0;
    float NextBurstAge=0.f;
    bool bSurgeBurst=false;
    uint8 LastImpactBeat=0;
    void RenderImpactBursts(const FVector& End, const FQuat& Basis, float Age);
    float NextClashImpact=0.f;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> DenseBeam;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ClashRings;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ClashSparks;
    UPROPERTY() TObjectPtr<class AWHLichBeamDuel> Duel;
    // A lost duel kept alive for its defeat camera; released from the finale.
    TWeakObjectPtr<class AWHLichBeamDuel> DefeatedDuel;
    TWeakObjectPtr<class UAbilitySystemComponent> ProtectedASC;
    // The duel's invulnerability, handed over at defeat and held until the loser is back up.
    TWeakObjectPtr<class UAbilitySystemComponent> DefeatProtectedASC;
    void ReleaseDefeatProtection();
    static constexpr float DuelWindow = BraceEnd + 12.f;
    float StormEndTime() const { return RainSeconds + (bLastStand ? DuelWindow+CounterEnd+.1f : 0.f); }
    bool StormActive(float Age) const;
    void WaitForDuelTarget(float Age);
    UPROPERTY(Replicated) float FailedShotAge = -100.f;
    UPROPERTY(Replicated) FVector_NetQuantize FailedShotHit;
    UPROPERTY(Replicated) FVector_NetQuantizeNormal FailedHitNormal;
    float NextSightCheck = 0.f;
    void BeginDuel(ACharacter* Player);
    void EndDuel();
    float PushProgress=0.f;
    bool bCheckedWall=false;
    FVector WallStart=FVector::ZeroVector;
    FVector WallStop=FVector::ZeroVector;
    UPROPERTY(Replicated) FVector_NetQuantizeNormal CounterWallNormal=FVector::ZeroVector;
    bool bWallBurstPlayed=false;
    float LastFootTravel=0.f;
    FVector DuelForward=FVector::ZeroVector;
    int32 NextClashSlot=0;
    float DuelStrideClock(float Age) const;
    UPROPERTY(Replicated) float ThirdStepAge=-1.f;
    UPROPERTY(Replicated) float SecondStepAge=-1.f;
    UPROPERTY(Replicated) float StepShotAge=-1.f;
    UPROPERTY() TObjectPtr<USoundWave> EffortA;
    UPROPERTY() TObjectPtr<USoundWave> EffortB;
    UPROPERTY() TObjectPtr<USoundWave> ResolveVoice;
    bool bResolveHeard=false;
    void PlayDuelVoice(USoundWave* Sound, float Gain, float Offset=0.f) const;
    UPROPERTY(Replicated) float WinShotAge=0.f;
    UPROPERTY(Replicated) bool bCounterWon=false;
    UPROPERTY(Replicated) TObjectPtr<ACharacter> DuelPoseTarget;
    UPROPERTY() TObjectPtr<UAnimSequence> DuelRaise;
    UPROPERTY() TObjectPtr<UAnimSequence> DuelBrace;
    UPROPERTY() TObjectPtr<UAnimSequence> DuelPush;
    UPROPERTY() TObjectPtr<class UAnimMontage> ActiveDuelMontage;
    TWeakObjectPtr<class UAnimInstance> DuelAnimator;
    void UpdateDuelPose();
    void StopDuelPose();
    // Lost duel: the loser is thrown to the burst point, stays down, then gets up.
    // Every machine drives the same frames from the replicated FailedShotAge.
    static constexpr float DefeatHoldSeconds = 1.f;
    // The defeat camera (and the loser's lock) outlives the get-up by this much;
    // invulnerability is released at the same moment.
    static constexpr float DefeatViewTail = .2f;
    UPROPERTY(Replicated) TObjectPtr<ACharacter> DefeatVictim;
    UPROPERTY(Replicated) FVector_NetQuantize DefeatStart;
    UPROPERTY(Replicated) FVector_NetQuantize DefeatLanding;
    UPROPERTY() TObjectPtr<UAnimSequence> DefeatFall;
    // Starts on DefeatFall's last (lying) pose and ends standing, so the montage blends out into idle.
    UPROPERTY() TObjectPtr<UAnimSequence> DefeatGetUp;
    UPROPERTY() TObjectPtr<class UAnimMontage> ActiveFallMontage;
    TWeakObjectPtr<class UAnimInstance> FallAnimator;
    float CachedDownTime = -1.f;
    float KnockdownShotAge = -100.f;
    bool bKnockdownLanded = false;
    float DefeatDownTime();
    float DefeatTotalSeconds() const;
    float DefeatFlightSeconds() const;
    bool IsDefeatKnockdown(float Age) const;
    FVector FindDefeatLanding(const ACharacter& Victim, const FVector& Axis) const;
    void UpdateDefeatKnockdown(float Age);
    void StopDefeatKnockdown();
    bool bVictoryCommitted=false;
    void ResolveCounterVictory();
    void UpdateCounterBeam(const TArray<ACharacter*>& Players);
    FVector CounterPalm() const;
    UPROPERTY() TObjectPtr<class UAnimSequence> PalmReach;
    UPROPERTY() TObjectPtr<class UAnimSequence> PalmReturn;
    void UpdatePalmPose(float Age);
    void ReturnFromPalmPose();
    bool bReached = false;
    bool bOpeningBlinkPending = false;
    bool bDepartureShown = false;
    void PushTowardEntrance(const class UBoxComponent& Bounds, const AActor* Room);
    bool SpawnMarshHands();
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ChargeSpiral;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> CastingSeals;
    void RenderChargeSpiral(FVector Tip, FVector Center, FVector Axis, float Progress);
    UPROPERTY(Replicated) FVector2D Extent=FVector2D::ZeroVector;
    UPROPERTY(Replicated) double StartTime=-1;
    UPROPERTY(Replicated) float RainSeconds=8.f;
    UPROPERTY(Replicated) FVector_NetQuantize BeamEnd;
    UPROPERTY(Replicated) FVector_NetQuantizeNormal GroundHitNormal = FVector::ZeroVector;
    UPROPERTY() TObjectPtr<class UNiagaraComponent> ContactBurst;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> ContactVolume;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> FailedShotSmoke;
    UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> FailedSmokeMID;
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
    TSet<TWeakObjectPtr<ACharacter>> FinaleHitPlayers;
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
    UPROPERTY() TObjectPtr<class UAudioComponent> BeamAudio;
    UPROPERTY() TObjectPtr<class UAudioComponent> BeamFlowAudio;
    uint8 StepsHeard = 0;
    TWeakObjectPtr<class USkeletalMeshComponent> GroundedMesh;
    float GroundBaseZ = 0.f;
    void PlayGroundedDuelStep(float StepAge);
    UPROPERTY() TObjectPtr<class USoundWave> CounterImpact;
    UPROPERTY() TObjectPtr<class USoundWave> GatherSound;
    UPROPERTY() TObjectPtr<class USoundWave> ReleaseSound;
    UPROPERTY() TArray<TObjectPtr<class USoundWave>> ThunderSounds;
    UPROPERTY() TObjectPtr<class USoundAttenuation> ThunderAttenuation;
    UPROPERTY() TObjectPtr<class USoundConcurrency> ThunderConcurrency;
    TArray<TWeakObjectPtr<UAudioComponent>> ThunderVoices;
    UPROPERTY() TArray<TObjectPtr<class USoundWave>> LastStandThunderRolls;
    UPROPERTY() TObjectPtr<class USoundWave> SkyFallSound;
    UPROPERTY() TObjectPtr<class USoundWave> SkyHitSound;
    UPROPERTY() TObjectPtr<class USoundConcurrency> SkyFallConcurrency;
    UPROPERTY() TObjectPtr<class USoundConcurrency> SkyHitConcurrency;
    UPROPERTY() TObjectPtr<class USoundAttenuation> BarrageAttenuation;
    UPROPERTY() TObjectPtr<class USoundConcurrency> StrikeConcurrency;
    uint64 HeardLastStandStrikes = 0;
    int32 SkySoundVolley = INDEX_NONE;
    int32 ForegroundSkySlot = INDEX_NONE;
    uint16 HeardSkyFalls = 0;
    uint16 HeardSkyHits = 0;
    TWeakObjectPtr<UAudioComponent> DistantRumble;
    UPROPERTY() TArray<TObjectPtr<class USoundWave>> SkyThunderSounds;
    int32 ClosestThunderStrike = INDEX_NONE;
    int32 ThunderVolley = INDEX_NONE;
    uint64 PendingNearThunder = 0;
    int32 DistantStrike = INDEX_NONE;
    void RenderThunder(float Since, int32 Count);
    float ThunderGain = .46f;
    ELichRainBeat HeardBeat = ELichRainBeat::Rain;
    bool bStrikeSpent=false;
    UPROPERTY(Replicated) TArray<FVector_NetQuantize> StormSites;
    uint64 ResolvedStormSites=0;
    TSet<TWeakObjectPtr<ACharacter>> StormVictims;
    uint64 VisibleWarnings=0, VisibleArcs=0;
    int32 VisualVolley=0;
    UPROPERTY(Replicated) TArray<int32> SkySiteIndices;
    bool InDuelStormLane(FVector Site,float Footprint) const;
    float StormImpactRadius(int32 Site) const;
    void PickStormSites();
    FVector StrikeLocation(int32 Index) const;
    void UpdateStorm(float Age,const TArray<ACharacter*>& Players);
    float MarshRadius(float Age) const;
    void RenderStorm(float Age);
    FVector Palm() const;
    void UpdateAuthority(float Age);
    void Render(float Age);
    void ClearHands();
    UPROPERTY(Replicated) float VictoryDissolveStart = -1.f;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> VictoryMotes;
    UPROPERTY() TObjectPtr<UMaterialInterface> VictoryRemnantMaterial;
    TArray<FVector> VictoryOrigins;
    TArray<float> VictoryBirthTimes;
    TArray<FTransform> VictoryPoses;
    FRandomStream VictoryRandom{7391};
    bool bVictoryVisualsFrozen = false;
    void RenderVictoryDissolve(float Elapsed);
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
