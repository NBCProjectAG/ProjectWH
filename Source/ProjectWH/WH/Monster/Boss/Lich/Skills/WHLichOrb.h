#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "WHLichOrb.generated.h"

class UInstancedStaticMeshComponent;
class USphereComponent;
class UStaticMeshComponent;
class UProjectileMovementComponent;
class UAnimSequence;

UCLASS()
class PROJECTWH_API AWHLichOrb : public AActor
{
    GENERATED_BODY()
public:
    AWHLichOrb();
    void Launch(const FVector& Velocity);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    void SetGuidance(APawn* Target, float Scale, float TurnRate, float BreakAngle, float Radius, float PullSpeed);
    FName DamageIdOnImpact;
    void UpdateCharge(USkeletalMeshComponent& HandMesh, const FVector& AimPoint, float Progress);
    virtual void Tick(float DeltaSeconds) override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Collision;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Visual;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UProjectileMovementComponent> Flight;
private:
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ChargeSparks;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SurfaceArcs;
    UPROPERTY(ReplicatedUsing=OnRep_FlightAppearance) bool bInFlight=false;
    UPROPERTY(ReplicatedUsing=OnRep_FlightAppearance) float ReleaseScale = 1.f;
    UFUNCTION() void OnRep_FlightAppearance();
    TWeakObjectPtr<APawn> GuidedTarget;
    float TurnDegreesPerSecond = 0.f;
    float BreakAngleDegrees = 0.f;
    UPROPERTY(Replicated) float AttractionRadius = 0.f;
    UPROPERTY(Replicated) float AttractionSpeed = 0.f;
    void PullNearbyPlayers(float Dt);
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> Wind;
    TArray<FVector> WindVertices;
    TArray<FLinearColor> WindColors;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Horizon;
    void DrawWind();
    void DrawOrbSurface(float DeltaSeconds);
    UPROPERTY() TObjectPtr<USkeletalMesh> ConductionUpperBody;
    UPROPERTY() TObjectPtr<UMaterialInterface> ConductionMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> ConductionMID;
    UPROPERTY() TObjectPtr<USkeletalMeshComponent> ConductionOverlay;
    TWeakObjectPtr<USkeletalMeshComponent> ImpactMesh;
    TArray<FName> AnchorBones;
    float BurstAge=-1.f;
    bool ImpactConsumed=false;
    void DrawImpact(float DeltaSeconds);
    UFUNCTION(NetMulticast,Reliable) void ShowImpact(ACharacter* Victim,FVector_NetQuantize Point);
    float SparkTime=0.f;
    UFUNCTION() void Impact(const FHitResult& Hit);
};

UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHLichOrbCast : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHLichOrbCast();
    friend class AWHLichRainFinale;
    friend class UWHLichSpearRack;
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 검은 비",meta=(DisplayName="마무리 광선 1회 피해 줄",ToolTip="타격 표(DT_WHDamage) 줄. 피해 = 리치 공격력 × 줄 계수")) FName FinaleDamageId=TEXT("Lich_Finale");
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 검은 비",meta=(DisplayName="검은 낙뢰 피해 줄",ToolTip="타격 표(DT_WHDamage) 줄. 피해 = 리치 공격력 × 줄 계수")) FName StormDamageId=TEXT("Lich_Storm");
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 검은 비",meta=(DisplayName="발악 광선 타격 간격",ToolTip="발악 패턴에서 맞빔 대상 외 플레이어의 재피격 간격입니다. 일반 검은 비 마무리 광선은 시전당 한 번 적중합니다.",ClampMin="0.05",Units="s")) float FinaleHitInterval=.35f;
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 검은 비",meta=(DisplayName="그로기 지속 시간",Units="s",ClampMin="0.2")) float FinaleGroggySeconds=4.f;
    UPROPERTY(Transient) TObjectPtr<class AWHLichRainFinale> Finale;
    UFUNCTION(BlueprintCallable,Category="리치|검은 비",meta=(DisplayName="검은 비 시전")) bool CastBlackRain(APawn* Target);
    friend class UWHLichDeadWave;
    friend class UWHLichRoyalSeal;
    friend class UWHLichScythe;
    friend class UWHLichFingerFlick;
    void CancelForPhaseChange();
    bool IsHeavyStaggerActive() const { return bHeavyStaggerActive; }
    bool CanBeginPhaseBlink() const { return !bHeavyStaggerActive && !Casting; }
    bool CanChooseSpell() const;
    bool CanUsePreTransformMagic() const;
    bool CanUseRain() const;
    UPROPERTY(EditDefaultsOnly, Category="리치|검은 비", meta=(DisplayName="변신 후 검은 비 재사용 대기시간", Units="s", ClampMin="0"))
    float ReaperRainCooldown = 35.f;
    bool StartLastStand(APawn* Target, const FVector& Floor, bool bEmergency = false);
    bool TryCastRain(APawn* Target, float Now);
    UFUNCTION(BlueprintCallable, Category="Lich") bool CastAt(APawn* Target);
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 구", meta=(DisplayName="검은 구 시전 모션", ToolTip="오른손에 구체를 모아 발사할 때 재생하는 모션입니다.")) TObjectPtr<UAnimSequence> CastAnimation;
    UPROPERTY(EditDefaultsOnly,Category="리치|동작", meta=(DisplayName="대기 모션", ToolTip="리치의 기본 대기 자세입니다.")) TObjectPtr<UAnimSequence> IdleAnimation;
    UPROPERTY(EditDefaultsOnly,Category="리치|동작", meta=(DisplayName="대경직 모션", ToolTip="대경직에 걸렸을 때 가슴의 보석을 짚는 모션입니다.")) TObjectPtr<UAnimSequence> HeavyStaggerAnimation;
    UFUNCTION(NetMulticast,Reliable) void SetHeavyStagger(bool bActive, float Duration);
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="리치|검은 구",meta=(DisplayName="적중 피해 줄", ToolTip="검은 구가 대상에 적중했을 때 쓰는 타격 표(DT_WHDamage) 줄. 피해 = 리치 공격력 × 줄 계수")) FName HitDamageId=TEXT("Lich_Orb");
    UPROPERTY(EditAnywhere,Category="리치|검은 구",meta=(ClampMin="1", DisplayName="시전 사거리", ToolTip="공격 대상을 탐색하는 최대 거리입니다. 단위는 cm입니다.")) float CastRange=900.f;
    UPROPERTY(EditAnywhere,Category="리치|검은 구",meta=(ClampMin=".1", DisplayName="다음 공격까지 대기시간", ToolTip="시전을 마친 뒤 다음 공격을 탐색할 때까지 기다리는 시간입니다. 단위는 초입니다.")) float Cooldown=5.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 검은 구",meta=(ClampMin="0",Units="cm",DisplayName="인력 반경")) float OrbPullRadius=250.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 검은 구",meta=(ClampMin="0",Units="cm/s",DisplayName="최대 수평 당김 속도")) float OrbPullSpeed=100.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 검은 구",meta=(ClampMin="1",DisplayName="구체 크기 배율")) float EmpoweredScale=3.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 검은 구",meta=(ClampMin="0.1",DisplayName="비행 속도 배율")) float EmpoweredSpeedScale=.75f;
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 검은 구",meta=(ClampMin="0",DisplayName="초당 최대 회전각")) float GuidanceTurnRate=40.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 검은 구",meta=(ClampMin="0",ClampMax="179",DisplayName="유도 해제 각도",ToolTip="진행 방향과 목표 방향 사이의 각도가 이 값을 넘으면 남은 비행 동안 직진합니다.")) float GuidanceBreakAngle=50.f;
    UPROPERTY(EditAnywhere,Category="리치|검은 구",meta=(ClampMin="1", DisplayName="구체 비행 속도", ToolTip="발사된 검은 구가 1초 동안 이동하는 거리입니다. 단위는 cm/s입니다.")) float ProjectileSpeed=800.f;
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void TickComponent(float Delta,ELevelTick Tick,FActorComponentTickFunction* Fn) override;
private:
    UFUNCTION(NetMulticast,Reliable) void PlayCast(UAnimSequence* Sequence, float Rate);
    UFUNCTION(NetMulticast,Reliable) void FinishCast();
    TObjectPtr<USkeletalMeshComponent> Body;
    TWeakObjectPtr<APawn> Aim;
    TWeakObjectPtr<AWHLichOrb> Held;
    UPROPERTY(Transient) TObjectPtr<class UWHLichPhaseOneWalk> Walk;
    // Retained for migrating existing Blueprint overrides to the combat AI component.
    UPROPERTY(BlueprintReadOnly, meta=(AllowPrivateAccess="true", DeprecatedProperty)) float RetreatSpeed = 90.f;
    UPROPERTY(BlueprintReadOnly, meta=(AllowPrivateAccess="true", DeprecatedProperty)) float NoticeRange = 1400.f;
    float CastProjectileSpeed=0.f;
    float NextSearch=0;
    // 검은 비 2단계부터 첫 손을 향해 더해지는 수평 이동 속도. 0이면 당기지 않는다.
    UPROPERTY(EditAnywhere, Category="리치|검은 비", meta=(ClampMin="0", Units="cm/s", DisplayName="첫 손 당김 속도", ToolTip="2단계부터 각 플레이어를 처음 붙잡은 손의 바닥 위치로 당기는 속도입니다. 0이면 당김을 끕니다."))
    float RainHandPullSpeed = 100.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 비", meta=(DisplayName="지팡이 시전 모션", ToolTip="리치가 왼손 지팡이를 들어 검은 비를 부르는 모션입니다.")) TObjectPtr<UAnimSequence> RainAnimation;
    UPROPERTY(Transient) TObjectPtr<class UWHBansheeCursedRainComponent> Rain;

    bool bRainCast = false;
    bool bRainReleased = false;
    bool Casting=false;
    bool bHeavyStaggerActive=false;
    UPROPERTY(Transient) TSubclassOf<UAnimInstance> LocomotionBeforeCast;
};






