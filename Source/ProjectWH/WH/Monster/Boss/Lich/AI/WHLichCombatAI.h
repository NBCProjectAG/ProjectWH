#pragma once
#include "CoreMinimal.h"
#include "AIController.h"
#include "WH/Audio/WHMusicTypes.h"
#include "BehaviorTree/BTTaskNode.h"
#include "Components/ActorComponent.h"
#include "WHLichCombatAI.generated.h"

class UWHLichOrbCast;
class UWHLichPhaseOneWalk;
class UWHBansheeCursedRainComponent;

// Add one BP subclass as a component on the boss for each additional phase-one spell.
UCLASS(Abstract, Blueprintable, ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHLichPlannedSkill : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHLichPlannedSkill() { bAutoActivate = true; }
    UPROPERTY(EditDefaultsOnly, Category="전투 계획", meta=(ClampMin="1",Units="cm",DisplayName="시전 사거리",ToolTip="이 행동을 선택할 수 있는 최대 대상 거리입니다.")) float Range=900.f;
    UPROPERTY(EditDefaultsOnly, Category="전투 계획", meta=(ClampMin="0.1",DisplayName="행동 비용",ToolTip="전투 계획에서 행동을 비교할 때 사용하는 비용입니다. 다른 조건이 같으면 낮은 값이 유리합니다.")) float Cost=1.f;
    UPROPERTY(EditDefaultsOnly, Category="전투 계획", meta=(DisplayName="붙잡힌 대상 필요",ToolTip="검은 비의 손에 붙잡힌 대상에게만 이 패턴을 계획합니다.")) bool bNeedsGrip=false;
    UFUNCTION(BlueprintNativeEvent, Category="전투 계획") bool CanPlanFor(APawn* Target) const;
    virtual bool CanPlanFor_Implementation(APawn*) const { return true; }
    UFUNCTION(BlueprintNativeEvent, Category="전투 계획") bool StartSkill(APawn* Target);
    virtual bool StartSkill_Implementation(APawn* Target) { return false; }
    UFUNCTION(BlueprintNativeEvent, Category="전투 계획") bool IsSkillRunning() const;
    virtual bool IsSkillRunning_Implementation() const { return false; }
    UFUNCTION(BlueprintNativeEvent, Category="전투 계획") void CancelSkill();
    virtual void CancelSkill_Implementation() {}
};

UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHLichCombatAI : public UActorComponent
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, Category="리치|전투 AI", meta=(ClampMin="1",Units="cm",DisplayName="감지 거리",ToolTip="전투 계획에서 주변 플레이어를 탐색하는 거리입니다. 검은 구 사거리가 더 크면 그 거리를 사용합니다.")) float NoticeRange=1400.f;
    UPROPERTY(EditAnywhere, Category="리치|전투 AI", meta=(ClampMin="1",Units="cm/s",DisplayName="접근 속도",ToolTip="시전 거리 밖의 대상에게 걸어갈 때의 초당 이동 거리입니다.")) float ApproachSpeed=90.f;
    UWHLichCombatAI();
    void SetFinalRestPose();
    void UpdateFinalDissolve();
    FTimerHandle FinalDissolveTimer;
    UPROPERTY(Replicated) double FinalRestTime = 0.;
    UPROPERTY() TObjectPtr<class UMaterialInterface> FinalBodyMaterial;
    UPROPERTY() TObjectPtr<class UMaterialInterface> MoteMaterial;
    UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> FinalBodyMID;
    UPROPERTY(Transient) TObjectPtr<class UInstancedStaticMeshComponent> FinalMotes;
    UFUNCTION() void OnRep_FinalRestPose();
    UPROPERTY(ReplicatedUsing=OnRep_FinalRestPose) bool bFinalRestPose=false;
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="리치|보스 에리어", meta=(DisplayName="전투 중 보스 에리어 지정"))
    void SetCombatArena(AWHChampionArena* Arena);
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="리치|전투 구역", meta=(DisplayName="보스 에리어",ToolTip="방에 등록되면 해당 방의 에리어가 자동 지정됩니다. 테스트 맵에서는 리치 인스턴스에 직접 지정할 수 있습니다."))
    TObjectPtr<class AWHChampionArena> CombatArena;
    UFUNCTION(BlueprintPure, Category="리치|전투 구역",meta=(DisplayName="보스 에리어 중앙 바닥 찾기",ToolTip="전투 구역 중앙 아래의 걸을 수 있는 지점을 반환합니다. 에리어나 바닥이 없으면 실패합니다. 서버에서 페이즈 전환 목적지를 구할 때 사용합니다."))
    bool GetArenaGroundCenter(FVector& GroundCenter) const;
    UPROPERTY(EditAnywhere, Category="리치|전투 AI", meta=(ClampMin="1", DisplayName="최대 회전 속도", ToolTip="대상을 향해 몸을 돌리는 최대 속도입니다. 단위는 초당 각도입니다."))
    float FacingTurnRate=180.f;
    UPROPERTY(EditDefaultsOnly, Category="리치|중앙 블링크", meta=(DisplayName="발동 잔여 체력 비율", ClampMin="0", ClampMax="1",ToolTip="현재 체력이 최대 체력의 이 비율 이하가 되면 중앙으로 한 번 이동합니다. 0이면 비활성화합니다.")) float BlinkHealthFraction=.60f;
    UPROPERTY(EditDefaultsOnly, Category="리치|라이프 베슬", meta=(DisplayName="라이프 베슬 클래스"))
    TSubclassOf<class AWHLichLifeVessel> LifeVesselClass;
    UPROPERTY(EditDefaultsOnly, Category="리치|라이프 베슬", meta=(DisplayName="정사각형 한 변 길이", Units="cm", ClampMin="100"))
    float VesselSquareSide = 600.f;
    UPROPERTY(EditDefaultsOnly, Category="리치|라이프 베슬", meta=(DisplayName="베슬 하나당 회복량 (%)", ClampMin="0", ClampMax="100", ToolTip="회복 주기마다 살아 있는 베슬 하나가 리치 최대 체력의 몇 퍼센트를 회복할지 설정합니다."))
    float VesselHealPercent = 1.f;
    UPROPERTY(EditDefaultsOnly, Category="리치|라이프 베슬", meta=(DisplayName="회복 간격", Units="s", ClampMin="0.1"))
    float VesselHealInterval = 1.f;
    UPROPERTY(EditDefaultsOnly, Category="리치|라이프 베슬", meta=(DisplayName="베슬 파괴 시 체력 손실 (%)", ClampMin="0", ClampMax="100", ToolTip="베슬 하나를 파괴하면 리치 최대 체력 기준으로 즉시 감소하는 비율입니다."))
    float VesselBreakPercent = 5.f;
    UPROPERTY(EditDefaultsOnly, Category="리치|라이프 베슬", meta=(DisplayName="부유 높이", Units="cm", ClampMin="0"))
    float VesselHoverHeight = 500.f;
    UPROPERTY(EditDefaultsOnly, Category="리치|라이프 베슬", meta=(DisplayName="베슬 파괴 후 부유 높이", Units="cm", ClampMin="0"))
    float PostVesselHoverHeight = 100.f;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 라이프 베슬", meta=(DisplayName="3페이즈 진입 체력 비율", ClampMin="0", ClampMax="1", ToolTip="2페이즈 의식 종료 후 이 비율 이하에서 중앙으로 블링크합니다. 0이면 비활성화합니다."))
    float ThirdPhaseHealthFraction = .30f;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 라이프 베슬", meta=(DisplayName="주기당 고정 회복량 (%)", ClampMin="0", ClampMax="100", ToolTip="베슬이 하나 이상 살아 있으면 주기마다 최대 체력의 이 비율을 회복합니다."))
    float ThirdPhaseHealPercent = 4.5f;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 라이프 베슬", meta=(DisplayName="고정 회복 간격", Units="s", ClampMin="0.1"))
    float ThirdPhaseHealInterval = .5f;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 라이프 베슬", meta=(DisplayName="베슬 파괴 시 체력 손실 (%)", ClampMin="0", ClampMax="100", ToolTip="각 베슬이 깨질 때 최대 체력 기준으로 한 번 차감합니다. 이전 회복량은 유지됩니다."))
    float ThirdPhaseBreakPercent = 10.f;
    bool IsChangingPhase() const { return bPhaseChangePending || BlinkAt >= 0. || bVesselRitual; }
    bool FindEscapeDestination(const APawn& Threat, float Distance, FVector& Destination) const;
    void PlayCombatBlinkVeil(bool bArrival) { ShowBlinkVeil(GetOwner()->GetActorLocation(), bArrival); }
    bool UsesEmpoweredOrb() const { return CombatPhase != ECombatPhase::One; }
    UAnimSequence* GetReaperIdle() const { return ReaperIdle; }
    USkeletalMeshComponent* GetReaperVisual() const { return ReaperVisual; }
    float GetReaperHeight() const { return ReaperHeight; }
    UPROPERTY(EditDefaultsOnly, Category="리치|최후의 발악", meta=(DisplayName="발동 체력 비율", ClampMin="0", ClampMax="1"))
    float LastStandHealthRatio = .1f;
    float LastStandFloor(float MaxHealth) const;
    friend class UWHLichOrbCast;
    void OnDamagedByField();
    void AllowFinalDefeat() { bFinalDefeat = true; }
    bool IsTransformedReaper() const { return bReaperForm; }
    bool TryBeginMarshWave(class UWHLichDeadWave& Wave);
    bool Plan();
    void Execute();
    void StopCombat();
    APawn* GetCloseGazeTarget() const { return FollowCue > 0. ? CloseGazeTarget.Get() : nullptr; }
protected:
    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
private:
    void UpdateRecoveryFlight(ACharacter& Boss, const FVector& Direction, float Distance, float DeltaTime);
    bool TryLeavePlayerHead(ACharacter& Boss);
    bool bRecoveryFlight = false;
    double NextPerchCheck = 0.;
    float RecoverySide = 1.f;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    void SpawnLifeVessels(const FVector& Center);
    void ClearLifeVessels();
    void BeginReaperTransformation();
    void SetVesselShield(bool Active);
    UFUNCTION() void OnRep_VesselShield();
    UPROPERTY(ReplicatedUsing=OnRep_VesselShield) bool bVesselShield = false;
    UPROPERTY() TObjectPtr<class UStaticMesh> ShieldMesh;
    UPROPERTY() TObjectPtr<class UMaterialInterface> ShieldMaterial;
    UPROPERTY(Transient) TObjectPtr<class UStaticMeshComponent> ShieldVisual;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Props) const override;
    void UpdateVesselRitual(float DeltaTime);
    void ChangeVesselHealthPercent(float Percent);
    UFUNCTION() void OnVesselBroken(class AWHBreakableProp* Vessel);
    float HoverStartZ = 0.f;
    float RiseProgress = 0.f;
    float HoverGroundCenterZ = 0.f;
    float DescentStartZ = 0.f;
    float DescentProgress = -1.f;
    float HealElapsed = 0.f;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 변신", meta=(DisplayName="변신 메시"))
    TObjectPtr<class USkeletalMesh> ReaperMesh;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 변신", meta=(DisplayName="부유 대기 모션"))
    TObjectPtr<class UAnimSequence> ReaperIdle;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 변신", meta=(DisplayName="변신체 높이", Units="cm", ClampMin="1"))
    float ReaperHeight = 265.f;
    UPROPERTY(ReplicatedUsing=OnRep_ReaperForm) bool bReaperForm = false;
    UFUNCTION() void OnRep_ReaperForm();
    UPROPERTY(Transient) TObjectPtr<class USkeletalMeshComponent> ReaperVisual;
    TWeakObjectPtr<class UWHLichReaperTrail> SweepTrail;
    // Set only after the final ritual succeeds.
    UPROPERTY(ReplicatedUsing=OnRep_CocoonStart) double CocoonStart = 0.;
    UFUNCTION() void OnRep_CocoonStart();
    bool bFinalRitualAttempted = false;
    bool bVesselRitual = false;
    double VesselChoirAt = 0.;
    EWHMusicStateType PreVesselMusic = EWHMusicStateType::Boss;
    bool bPhaseChangePending = false;
    TArray<TWeakObjectPtr<class AWHLichLifeVessel>> LifeVessels;
    bool bSpentLastStand = false;
    bool bFinalDefeat = false;
    bool TryEmergencyLastStand();
    enum class EAction : uint8 { Approach, Rain, Orb, Extra, RearBlinkSlash, ChargedSlash, ReaperSweep };
    struct FStep { EAction Action; UWHLichPlannedSkill* Skill=nullptr; };
    UPROPERTY(Transient) TObjectPtr<UWHLichOrbCast> Spells;
    UPROPERTY(Transient) TObjectPtr<UWHLichPhaseOneWalk> Walk;
    UPROPERTY(Transient) TObjectPtr<UWHBansheeCursedRainComponent> Rain;
    UPROPERTY(Transient) TArray<TObjectPtr<UWHLichPlannedSkill>> Skills;
    UPROPERTY(Transient) TObjectPtr<UWHLichPlannedSkill> ActiveSkill;
    TWeakObjectPtr<APawn> Target;
    FStep NextStep{EAction::Approach};
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 사선 내려베기", meta=(DisplayName="베면서 전진하는 거리",Units="cm",ClampMin="100")) float SweepWidth = 420.f;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 사선 내려베기", meta=(DisplayName="낫날 피해",ClampMin="0")) float SweepDamage = 45.f;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 사선 내려베기", meta=(DisplayName="재사용 대기시간",Units="s",ClampMin="0")) float SweepCooldown = 5.f;
    UPROPERTY() TObjectPtr<class UAnimSequence> SweepAnimation;
    UPROPERTY(ReplicatedUsing=OnRep_SweepStart) double SweepStart = -1.;
    UFUNCTION() void OnRep_SweepStart();
    bool BeginSweep(APawn& Victim);
    void InitSweepMeshLocal();
    void BeginChargedSlash(APawn& Victim);
    void UpdateChargedSlash();
    UFUNCTION() void OnRep_ChargeCue();
    UPROPERTY(ReplicatedUsing=OnRep_ChargeCue) double ChargeCue = 0.;
    UPROPERTY() TObjectPtr<UAnimSequence> ChargeSlash;
    UPROPERTY() TObjectPtr<UAnimSequence> ChargeRecovery;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 기모아 베기", meta=(DisplayName="발동 거리", Units="cm", ClampMin="0"))
    float ChargeRange = 20000.f;
    FVector ChargeAim;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 기모아 베기", meta=(DisplayName="거대 검기 피해", ClampMin="0"))
    float ChargeDamage = 65.f;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 기모아 베기", meta=(DisplayName="재사용 대기시간", Units="s", ClampMin="0"))
    float ChargeCooldown = 9.f;
    double NextCharge = 0.;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 낫 연계", meta=(DisplayName="되올려베기 선택 거리", Units="cm",ClampMin="0"))
    float RisingCutRange = 260.f;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 낫 연계", meta=(DisplayName="되올려베기 피해",ClampMin="0"))
    float RisingCutDamage = 45.f;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 낫 연계", meta=(DisplayName="검기 피해",ClampMin="0"))
    float BladeWaveDamage = 36.f;
    UPROPERTY() TObjectPtr<class UAnimSequence> RisingCut;
    UPROPERTY() TObjectPtr<class UAnimSequence> CloseSlash;
    // Positive for the melee return, negative for the blade wave.
    UPROPERTY(ReplicatedUsing=OnRep_FollowCue) double FollowCue = 0.;
    UFUNCTION() void OnRep_FollowCue();
    bool bWaveReleased = false;
    UPROPERTY(Replicated) TObjectPtr<APawn> CloseGazeTarget;
    FTransform FollowOrigin, FollowPose;
    int32 FollowContactFrame = 38;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 후방 기습", meta=(DisplayName="최대 발동 거리", Units="cm", ClampMin="0"))
    float RearBlinkRange = 1400.f;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 후방 기습", meta=(DisplayName="재사용 대기시간", Units="s", ClampMin="0"))
    float RearBlinkCooldown = 14.f;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 후방 기습", meta=(DisplayName="장판 피격 시 추가 쿨타임 감소", Units="s", ClampMin="0"))
    float FieldBlinkReduction = 2.f;
    double LastFieldHit = -1000.;
    double NextRearBlink = 0.;
    bool bRearSlash = false;
    bool bRearSnapReleased = false;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 후방 기습", meta=(DisplayName="딱밤 적중 반경", Units="cm", ClampMin="0"))
    float RearFlickRadius = 225.f;
    bool FindRearSpot(const APawn& Victim,FVector& Spot) const;
    void BeginRearSlash(APawn& Victim);
    void PlanCloseSlash(APawn& Victim);
    void UpdateFollow();
    UPROPERTY() TObjectPtr<UAnimSequence> FallingSlash;
    UPROPERTY() TObjectPtr<UAnimSequence> FallingRecovery;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 낫 연계", meta=(DisplayName="블링크 종베기 피해",ClampMin="0"))
    float FallingDamage = 55.f;
    UPROPERTY(EditDefaultsOnly, Category="리치|3페이즈 공중 내려찍기", meta=(DisplayName="블링크 내려찍기 예측 시간", Units="s", ClampMin="0"))
    float FallingLeadSeconds = .4f;
    UPROPERTY(ReplicatedUsing=OnRep_FallingCue) double FallingCue = 0.;
    UFUNCTION() void OnRep_FallingCue();
    bool BeginFalling(APawn& Victim);
    void UpdateFalling();
    void HitSweepFrame(int32 Frame,int32 Previous,const FTransform& Sample,const FTransform& PrevPose,float Damage,bool bCloseSlash=false);
    void UpdateSweep();
    void EndSweep(bool bCompleted = false);
    FTransform SweepPose(float Alpha) const;
    FVector BladePoint(int32 Frame, int32 Point, const FTransform& Pose,bool bCloseSlash=false) const;
    FTransform SweepMeshLocal;
    FVector SweepOrigin, SweepPass, SweepHeading, SweepSide;
    float InitialSweepYaw = 0.f, PassYaw = 0.f;
    double NextSweep = 0.;
    int32 LastSweepFrame = 39;
    TSet<TWeakObjectPtr<APawn>> SweepHits;
    double ExtraRecovery=0.;
    bool bLastWasOrb=false;
    enum class ECombatPhase : uint8 { One, Two, Three };
    ECombatPhase CombatPhase = ECombatPhase::One;
    double BlinkAt=-1., NextBlinkCheck=0.;
    bool UpdateBlink(double Now);
    UFUNCTION(NetMulticast,Reliable) void ShowBlinkVeil(FVector_NetQuantize10 Location,bool bArrival);
    bool HasStepSpace(const FVector& Direction) const;
};

UCLASS()
class PROJECTWH_API AWHLichCombatController : public AAIController
{
    GENERATED_BODY()
protected:
    virtual void OnPossess(APawn* InPawn) override;
    virtual void OnUnPossess() override;
private:
    UPROPERTY(Transient) TObjectPtr<class UBehaviorTree> CombatTree;
};

UCLASS()
class PROJECTWH_API UWHBTTask_LichPlan : public UBTTaskNode
{
    GENERATED_BODY()
public:
    UWHBTTask_LichPlan();
    virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& Tree, uint8* Memory) override;
};
UCLASS()
class PROJECTWH_API UWHBTTask_LichExecute : public UBTTaskNode
{
    GENERATED_BODY()
public:
    UWHBTTask_LichExecute();
    virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& Tree, uint8* Memory) override;
};
