#pragma once
#include "CoreMinimal.h"
#include "WH/Monster/Boss/Lich/AI/WHLichCombatAI.h"
#include "WHLichSpear.generated.h"

class UAnimSequence;

UENUM(BlueprintType)
enum class EWHLichSpearPhase : uint8 { Stored, Warning, Flight, Rising, Rain };

USTRUCT()
struct FWHLichSpearState
{
    GENERATED_BODY()
    UPROPERTY() EWHLichSpearPhase Phase=EWHLichSpearPhase::Stored;
    UPROPERTY() FVector_NetQuantize10 Origin;
    UPROPERTY() FVector_NetQuantize10 WaterCenter;
    UPROPERTY() FVector_NetQuantizeNormal InitialDirection=FVector::ForwardVector;
    UPROPERTY() FVector_NetQuantizeNormal Direction=FVector::ForwardVector;
    UPROPERTY() double Start=0.;
    UPROPERTY() float Duration=.35f;
};

USTRUCT()
struct FWHWingLaserCue
{
    GENERATED_BODY()
    UPROPERTY() double FireAt=-1.;
    UPROPERTY() FVector_NetQuantize10 Ground=FVector::ZeroVector;
    UPROPERTY() TArray<FVector_NetQuantize10> Impacts;
    UPROPERTY() TArray<float> FireOffsets;
};

UCLASS(ClassGroup=(Monster),meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHLichSpearRack : public UWHLichPlannedSkill
{
    GENERATED_BODY()
public:
    UWHLichSpearRack();
    void CancelForPhaseChange();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(EditDefaultsOnly,Category="리치|3페이즈 검은 창",meta=(DisplayName="마법진 전개 시간",ClampMin=".1",Units="s"))
    float WingOpenTime=.85f;
    UPROPERTY(EditDefaultsOnly,Category="리치|3페이즈 검은 창",meta=(DisplayName="등 뒤 거리",ClampMin="0",Units="cm"))
    float WingDepth=115.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|3페이즈 검은 창",meta=(DisplayName="폭격 묶음 횟수",ClampMin="1",ClampMax="30")) int32 LaserCount=5;
    UPROPERTY(EditDefaultsOnly,Category="리치|3페이즈 검은 창",meta=(DisplayName="발사 간격",ClampMin=".4",Units="s")) float LaserInterval=1.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|3페이즈 검은 창",meta=(DisplayName="폭격 산포 반경",ClampMin="1",Units="cm")) float LaserRadius=100.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|3페이즈 검은 창",meta=(DisplayName="개별 레이저 적중 반경",ClampMin="1",Units="cm")) float LaserHitRadius=9.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|3페이즈 검은 창",meta=(DisplayName="폭격 1회 피해",ClampMin="0")) float LaserDamage=15.f;
    UPROPERTY(EditAnywhere,Category="리치|검은 창",meta=(DisplayName="발사 예고 시간",ToolTip="조준을 시작한 순간부터 창을 던질 때까지의 시간입니다.",Units="s",ClampMin=".05")) float WarningTime=.35f;
    UPROPERTY(EditAnywhere,Category="리치|검은 창",meta=(DisplayName="최소 발사 간격",ToolTip="두 창의 발사 사이에 확보할 최소 시간입니다.",Units="s",ClampMin=".1")) float ShotInterval=1.f;
    UPROPERTY(EditAnywhere,Category="리치|검은 창",meta=(DisplayName="적중 피해 줄",ToolTip="창 한 자루가 플레이어에게 적중했을 때 쓰는 타격 표(DT_WHDamage) 줄. 피해 = 리치 공격력 × 줄 계수")) FName DamageId=TEXT("Lich_Spear");
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창",meta=(DisplayName="창 메시",ToolTip="원점이 창끝이고 앞쪽이 X축인 메시를 사용합니다.")) TObjectPtr<UStaticMesh> SpearMesh;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창",meta=(DisplayName="창 재질",ToolTip="창 몸체와 창끝의 발광을 표시하는 재질입니다.")) TObjectPtr<UMaterialInterface> SpearMaterial;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창",meta=(DisplayName="창끝 섬광 재질",ToolTip="발사 직전의 붉은 섬광과 비행 잔상을 표시하는 재질입니다.")) TObjectPtr<UMaterialInterface> TipMaterial;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|소환",meta=(DisplayName="창 한 쌍의 위치",ToolTip="배열 한 줄마다 좌우에 한 자루씩 소환합니다. X는 앞쪽 거리, Y는 좌우 간격의 절반, Z는 높이이며 단위는 cm입니다. 위쪽 쌍부터 차례로 발사합니다."))
    TArray<FVector> PairOffsets;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|소환",meta=(DisplayName="재소환 대기 시간",ToolTip="마지막 창을 발사한 뒤 다음 소환이 가능해질 때까지 걸리는 시간입니다.",Units="s",ClampMin="0"))
    float SummonCooldown=8.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|소환",meta=(DisplayName="창 생성 시점",ToolTip="소환 동작에서 창이 나타나는 시점입니다. 0은 시작, 1은 동작 종료입니다.",ClampMin="0",ClampMax="1"))
    float SpawnFraction=.45f;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|소환",meta=(DisplayName="소환 동작",ToolTip="비워 두면 리치의 검은 비 시전 동작을 사용합니다."))
    TObjectPtr<UAnimSequence> SummonAnimation;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|배치",meta=(DisplayName="부유 높낮이",ToolTip="대기 중 창이 위아래로 움직이는 최대 편차입니다. 0이면 고정됩니다.",Units="cm",ClampMin="0"))
    float BobHeight=1.5f;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|배치",meta=(DisplayName="부유 속도",ToolTip="값이 클수록 빠르게 오르내립니다. 6.28이면 약 1초에 한 번 왕복합니다.",ClampMin="0"))
    float BobRate=2.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|배치",meta=(DisplayName="대기 상하 각도",ToolTip="음수면 창끝을 아래로 기울입니다.",Units="deg"))
    float RestPitch=-5.13f;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|배치",meta=(DisplayName="대기 안쪽 각도",ToolTip="양수면 양쪽 창끝이 리치의 중앙 방향을 향합니다.",Units="deg"))
    float RestInwardYaw=3.434f;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|조준",meta=(DisplayName="단독 발사 거리",ToolTip="리치가 주 공격 대상을 조준 중이지 않을 때 발사할 수 있는 거리입니다. 시전 사거리 이내에서 적용합니다.",Units="cm",ClampMin="0"))
    float SoloRange=340.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|조준",meta=(DisplayName="다른 플레이어 우선",ToolTip="주 공격이 겨누는 플레이어 외의 유효한 대상을 우선합니다."))
    bool PreferOtherTarget=true;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|조준",meta=(DisplayName="대상 확인 간격",ToolTip="대기 중 다음 발사 대상을 다시 찾는 간격입니다.",Units="s",ClampMin=".01"))
    float ScanInterval=.08f;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|조준",meta=(DisplayName="가슴 뼈 우선순위",ToolTip="위에서부터 찾아 유효한 첫 번째 가슴 뼈를 겨눕니다. 비어 있거나 찾지 못하면 대체 높이를 사용합니다."))
    TArray<FName> AimBones;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|조준",meta=(DisplayName="조준 높이 보정",ToolTip="가슴 또는 대체 조준점에서 위로 더할 거리입니다. 음수면 낮아집니다.",Units="cm"))
    float AimOffset=0.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|조준",meta=(DisplayName="대체 높이 비율",ToolTip="가슴 뼈가 없을 때 캡슐 중심부터 위로 적용할 높이입니다. 1은 캡슐 꼭대기입니다.",ClampMin="0",ClampMax="1"))
    float FallbackHeight=.45f;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|조준",meta=(DisplayName="창끝에서 회전축까지",ToolTip="창끝에서 자루 방향으로 잰 거리입니다. 기본 창의 중점은 77.5cm입니다.",Units="cm",ClampMin="0"))
    float PivotDistance=77.5f;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|조준",meta=(DisplayName="예고 중 회전 비율",ToolTip="발사 예고 시간 중 회전에 쓰는 비율입니다. 1은 예고 끝까지 부드럽게 회전합니다.",ClampMin=".01",ClampMax="1"))
    float TurnFraction=.88f;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|비행",meta=(DisplayName="창 비행 속도",ToolTip="발사 후 창이 초당 이동하는 거리입니다.",Units="cm/s",ClampMin="1"))
    float FlightSpeed=1100.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|비행",meta=(DisplayName="최대 비행 시간",ToolTip="충돌하지 않은 창이 발사 후 사라질 때까지의 시간입니다.",Units="s",ClampMin=".01"))
    float FlightLifetime=2.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|비행",meta=(DisplayName="충돌 반경",ToolTip="창끝 궤적을 따라 검사하는 구의 반경입니다.",Units="cm",ClampMin=".1"))
    float HitRadius=8.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|연출",meta=(DisplayName="창끝 섬광 크기",ToolTip="붉은 섬광의 표시 크기입니다. 값이 클수록 멀리서도 크게 보입니다.",Units="cm",ClampMin="0"))
    float FlashSize=52.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|연출",meta=(DisplayName="잔상 최대 길이",ToolTip="비행 중 창 뒤에 생기는 잔상의 최대 길이입니다. 0이면 숨깁니다.",Units="cm",ClampMin="0"))
    float TrailLength=185.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|연출",meta=(DisplayName="잔상 폭",ToolTip="잔상의 가장 두꺼운 부분 지름입니다. 0이면 숨깁니다.",Units="cm",ClampMin="0"))
    float TrailWidth=10.5f;
    UPROPERTY(EditDefaultsOnly,Category="리치|검은 창|연출",meta=(DisplayName="잔상 시작 거리",ToolTip="창끝에서 자루 쪽으로 잰 잔상의 시작 위치입니다.",Units="cm",ClampMin="0"))
    float TrailOffset=52.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 창비",meta=(DisplayName="창비 지속 시간",Units="s",ClampMin=".5"))
    float RainDuration=10.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 창비",meta=(DisplayName="낙하 범위 반경",Units="cm",ClampMin="10"))
    float RainRadius=145.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 창비",meta=(DisplayName="창비 추적 속도",Units="cm/s",ClampMin="0"))
    float RainSpeed=760.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 창비",meta=(DisplayName="첫 착탄 전방 거리",ClampMin="0",Units="cm"))
    float RainStartOffset=150.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 창비",meta=(DisplayName="초기 접근 속도",ClampMin="1",Units="cm/s"))
    float RainApproachSpeed=1200.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 창비",meta=(DisplayName="창비 피해 간격",Units="s",ClampMin=".1"))
    float RainHitInterval=.5f;
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 창비",meta=(DisplayName="창비 1회 피해 줄",ToolTip="타격 표(DT_WHDamage) 줄. 피해 = 리치 공격력 × 줄 계수"))
    FName RainDamageId=TEXT("Lich_SpearRain");
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 창비",meta=(DisplayName="마무리 거대 창 크기 배율",ClampMin="1"))
    float FinalSpearScale=2.6f;
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 창비",meta=(DisplayName="마무리 거대 창 피해 줄",ToolTip="타격 표(DT_WHDamage) 줄. 피해 = 리치 공격력 × 줄 계수"))
    FName FinalSpearDamageId=TEXT("Lich_FinalSpear");
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 창비",meta=(DisplayName="마무리 창 비행 시간",ClampMin=".05",Units="s"))
    float FinalFlightTime=.16f;
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 창비",meta=(DisplayName="마무리 충격파 반경",ClampMin="0",Units="cm"))
    float FinalImpactRadius=280.f;
    UAnimSequence* GetSummonAnimation() const;
    virtual bool CanPlanFor_Implementation(APawn* Target) const override;
    virtual bool StartSkill_Implementation(APawn* Target) override;
    virtual bool IsSkillRunning_Implementation() const override { return SummonEnds>0.; }
    virtual void CancelSkill_Implementation() override;
    virtual void TickComponent(float Delta,ELevelTick Tick,FActorComponentTickFunction* Fn) override;
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    UPROPERTY(Transient) TObjectPtr<class UWHLichOrbCast> Spells;
    UPROPERTY(Transient) TArray<TObjectPtr<class AWHLichSpear>> Stock;
    TWeakObjectPtr<class AWHLichSpear> Pending;
    TWeakObjectPtr<class AWHLichSpear> ActiveRain;
    double SummonEnds=0., NextShot=0., NextSummon=0., NextScan=0.;
    bool bStockCreated=false;
    UPROPERTY(Transient) TObjectPtr<UWHLichCombatAI> Combat;
    UPROPERTY(ReplicatedUsing=OnRep_WingStart) double WingStart=-1.;
    UPROPERTY(Replicated) FTransform WingFrame;
    bool bWingsFullyOpen=false;
    UFUNCTION() void OnRep_WingStart();
    UPROPERTY() TObjectPtr<UStaticMesh> SealPlane;
    UPROPERTY() TObjectPtr<UMaterialInterface> SealMaterial;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> WingSeals;
    UPROPERTY(Replicated) FWHWingLaserCue LaserCue;
    UPROPERTY() TObjectPtr<UMaterialInterface> LaserWarningMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> LaserMaterial;
    UPROPERTY() TObjectPtr<UStaticMesh> LaserCylinder;
    UPROPERTY(Transient) TArray<TObjectPtr<class UDecalComponent>> LaserWarnings;
    UPROPERTY() TObjectPtr<UStaticMesh> ImpactSphere;
    UPROPERTY() TObjectPtr<UMaterialInterface> ImpactMaterial;
    UPROPERTY(Transient) TArray<TObjectPtr<class UInstancedStaticMeshComponent>> WingImpacts;
    double ImpactStarts[6]={};
    void DrawWingContact(int32 Slot,double Now,double FireTime,const FVector& Ground);
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> LaserVisuals;
    TWeakObjectPtr<APawn> LaserTarget;
    int32 ShotsFired=0;
    bool bShotArmed=false;
    uint8 FiredSealMask=0;
    TSet<TWeakObjectPtr<ACharacter>> HitThisBarrage;
    void ApplyWingLaserImpact(const FVector& Impact);
    void AdvanceVolley(double Now);
    void DrawWingLaser(double Now);
    void EndVolley();
    void DrawWingSeals();
    void ClearWingSeals();
    APawn* ChooseTarget() const;
    void ClearStock();
};

UCLASS()
class PROJECTWH_API AWHLichSpear : public AActor
{
    GENERATED_BODY()
public:
    AWHLichSpear();
    void Configure(int32 Index);
    void Arm(APawn* Target,float Duration);
    void CancelWarning();
    void Fire();
    virtual void Tick(float Dt) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UFUNCTION(BlueprintPure) EWHLichSpearPhase GetPhase() const {return State.Phase;}
    double FireTime() const {return State.Start+State.Duration;}
private:
    UPROPERTY(Replicated) int32 Slot=0;
    UPROPERTY(Replicated) FWHLichSpearState State;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Blade;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Material;
    UPROPERTY() TObjectPtr<class UMaterialBillboardComponent> TipFlash;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TipGlow;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> FlightTrail;
    UPROPERTY(Transient) TObjectPtr<UWHLichSpearRack> Settings;
    float LastGlow=-1.f;
    double Clock() const;
    void UpdateStored();
    UPROPERTY(Replicated) FVector_NetQuantize10 RainCenter;
    UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Needles;
    TWeakObjectPtr<APawn> RainTarget;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> FineDust;
    struct FDrop { FVector Source; FVector Ground; double Born; float Size; };
    TArray<FDrop> Drops;
    UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> RainTrails;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ManaMotes;
    UPROPERTY() TObjectPtr<UMaterialInterface> UnweaveMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> FinalInk;
    TArray<FTransform> MoteTransforms;
    void AddManaMotes(const FVector& Tip,const FVector& Forward,float Length,float Time,int32 Seed,bool bLarge);
    TArray<FTransform> TrailTransforms;
    TArray<FTransform> DropTransforms;
    TArray<TPair<float,FVector>> LandingHistory;
    bool bRainApproaching=true;
    FVector RainVelocity=FVector::ZeroVector;
    double NextImpact=0.;
    int32 SpawnedDrops=0;
    bool bRainShot=false;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> WaterSurface;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> WaterMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> EnteringMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> EnteringInstance;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> FinalSpear;
    TSet<TWeakObjectPtr<AActor>> FinalSpearHits;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> ImpactSurface;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> ImpactMaterial;
    UPROPERTY() TObjectPtr<class USoundBase> GroundImpactSound;
    UPROPERTY() TObjectPtr<UMaterialInterface> StoneFractureMaterial;
    bool bImpactStarted=false;
    float FinalSweepProgress=0.f;
    void TickGroundImpact(float ImpactAge);
    void TickFinalSpear(float Elapsed);
    void UpdateWater(float Age,float Closing);
    void TickRain(float Dt,float Age);
    void Strike(const FHitResult& Hit,FName DamageId);
};
