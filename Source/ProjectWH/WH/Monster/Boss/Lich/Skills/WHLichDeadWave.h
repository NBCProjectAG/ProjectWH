#pragma once
#include "CoreMinimal.h"
#include "WH/Monster/Boss/Lich/AI/WHLichCombatAI.h"
#include "WH/Monster/Banshee/WHBansheeCursedRain.h"
#include "WHLichDeadWave.generated.h"

class UInstancedStaticMeshComponent;
class UAnimSequence;
class UWHLichOrbCast;
USTRUCT()
struct FWHDeadWaveCast
{
    GENERATED_BODY()
    UPROPERTY() FVector_NetQuantize10 Ground=FVector::ZeroVector;
    UPROPERTY() bool bTide=false;
    UPROPERTY() bool bMarsh=false;
    UPROPERTY() float Yaw=0;
    UPROPERTY() double Start=-1;
    UPROPERTY() TArray<float> StopDistances;
};
UCLASS(ClassGroup=(Monster),meta=(BlueprintSpawnableComponent,DisplayName="망자의 파도"))
class PROJECTWH_API UWHLichDeadWave : public UWHLichPlannedSkill
{
    GENERATED_BODY()
public:
    UWHLichDeadWave();
    UPROPERTY(EditDefaultsOnly,Category="리치|망자의 파도",meta=(DisplayName="예고 시간",ToolTip="지팡이를 들어 바닥을 찍기까지 걸리는 시간입니다.",ClampMin=".15",Units="s")) float Warning=.9f;
    UPROPERTY(EditDefaultsOnly,Category="리치|망자의 파도",meta=(DisplayName="전파 속도",ToolTip="파도 앞면이 초당 이동하는 거리입니다.",ClampMin="10",Units="cm/s")) float Speed=560.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|망자의 파도",meta=(DisplayName="부채꼴 전체 각도",ToolTip="고정된 방향을 중심으로 좌우에 펼쳐지는 전체 각도입니다.",ClampMin="5",Units="deg",ClampMax="170")) float Spread=95.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|망자의 파도",meta=(DisplayName="앞면 두께",ToolTip="피해 판정이 발생하는 앞면의 두께입니다.",ClampMin="2",Units="cm")) float Width=64.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|망자의 파도",meta=(DisplayName="파도 높이",ToolTip="지면에서 파도가 닿는 높이입니다.",ClampMin="10",Units="cm")) float Height=110.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|망자의 파도",meta=(DisplayName="적중 피해 줄",ToolTip="한 번의 파도에 대상별 한 번 적용하는 타격 표(DT_WHDamage) 줄. 피해 = 리치 공격력 × 줄 계수")) FName DamageId=TEXT("Lich_DeadWave");
    UPROPERTY(EditDefaultsOnly,Category="리치|망자의 파도",meta=(DisplayName="밀어내기 속도",ToolTip="적중한 대상을 바깥으로 밀어내는 수평 속도입니다.",ClampMin="0",Units="cm/s")) float Push=510.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|망자의 파도",meta=(DisplayName="재사용 대기 시간",ToolTip="시전 시작부터 다음 시전까지의 최소 시간입니다.",ClampMin=".1",Units="s")) float Cooldown=12.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|망자의 파도",meta=(DisplayName="지팡이 내려찍기 동작",ToolTip="망자의 파도를 내보낼 때 재생하는 애니메이션입니다.")) TObjectPtr<UAnimSequence> StrikeAnimation;
    UPROPERTY(EditDefaultsOnly,Category="리치|망자의 파도",meta=(DisplayName="안개 재질",ToolTip="전진하는 파도의 안개에 입힐 재질입니다.")) TObjectPtr<UMaterialInterface> Mist;
    UPROPERTY(EditDefaultsOnly,Category="리치|망자의 파도",meta=(DisplayName="망령 얼굴 재질",ToolTip="파도에 나타나는 망령 얼굴에 입힐 재질입니다.")) TObjectPtr<UMaterialInterface> Face;
    UPROPERTY(EditDefaultsOnly,Category="리치|망자의 파도",meta=(DisplayName="망자 손 메시",ToolTip="파도 속에서 솟아나는 손에 사용할 메시입니다.")) TObjectPtr<UStaticMesh> Hand;
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 해일",meta=(DisplayName="차수별 높이 (1차·2차·3차)",Units="cm",ClampMin="10"))
    FVector TideHeights=FVector(85,300,490);
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 해일",meta=(DisplayName="1차에서 2차 간격",Units="s",ClampMin=".25"))
    float SecondDelay=1.35f;
    UPROPERTY(EditDefaultsOnly,Category="리치|강화 해일",meta=(DisplayName="2차에서 3차 간격",Units="s",ClampMin=".25"))
    float ThirdDelay=1.85f;
    UPROPERTY(EditDefaultsOnly,Category="리치|3페이즈 늪 파도",meta=(DisplayName="늪 유지 시간",ToolTip="파도가 각 지점을 통과한 순간부터 디졸브를 시작할 때까지의 시간입니다.",ClampMin="0",Units="s"))
    float MarshLifetime=5.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|3페이즈 늪 파도",meta=(DisplayName="발사 후 정지 시간",Units="s",ClampMin="0"))
    float MarshRecovery=1.f;
    UPROPERTY(EditDefaultsOnly,Category="리치|3페이즈 늪 파도",meta=(DisplayName="늪 디졸브 시간",ClampMin=".05",Units="s"))
    float MarshFade=.85f;
    UPROPERTY(EditDefaultsOnly,Category="리치|3페이즈 늪 파도",meta=(DisplayName="늪 파도 시전 사거리",ClampMin="1",Units="cm"))
    float MarshCastRange=5000.f;
    bool IsOnMarsh(const FVector& Foot) const;
    bool CoversGroup(APawn* Target) const;
    virtual bool CanPlanFor_Implementation(APawn* Target) const override;
    virtual bool StartSkill_Implementation(APawn* Target) override;
    virtual bool IsSkillRunning_Implementation() const override;
    virtual void CancelSkill_Implementation() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void TickComponent(float Dt,ELevelTick Tick,FActorComponentTickFunction* Fn) override;
    UPROPERTY(ReplicatedUsing=OnRep_Cast) FWHDeadWaveCast CastState;
    UFUNCTION() void OnRep_Cast();
    UPROPERTY() TObjectPtr<UWHLichOrbCast> Spells;
    UPROPERTY() TObjectPtr<UStaticMesh> Sphere;
    UPROPERTY() TObjectPtr<UStaticMesh> Plane;
    UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Banks;
    UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Faces;
    UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Hands;
    UPROPERTY() TObjectPtr<UMaterialInterface> TideMaterial;
    UPROPERTY(Transient) TObjectPtr<class UProceduralMeshComponent> TideSurface;
    TSet<TWeakObjectPtr<ACharacter>> Passed[3];
    void DrawTide(int32 Stage,float Age,float Radius);
    UPROPERTY() TObjectPtr<UMaterialInterface> MarshMaterial;
    UPROPERTY(Transient) TArray<TObjectPtr<class UDecalComponent>> MarshLanes;
    void DrawMarsh(float TravelAge);
    void ClearMarsh();
    TWeakObjectPtr<class AWHLichWaveMarshHands> MarshHands;
    double ReadyAt=0;
    float LastRadius[3]={};
    bool bPlayingPose=false;
    double Clock() const;
    void UpdateVisuals(float Age,float Radius);
    bool AdvanceLanes(int32 Stage,float Radius);
    void ApplyFront(int32 Stage,float Radius);
    void FinishPose();
};
UCLASS()
class PROJECTWH_API AWHLichWaveMarshHands : public AWHBansheeCursedRain
{
    GENERATED_BODY()
public:
    virtual FVector ConstrainHandAnchor(const FVector& Anchor, const FVector& Feet) const override;
    virtual bool IsTargetInRange(ACharacter* Target) const override;
protected:
    virtual bool AreDropsFalling(float) const override { return false; }
    virtual bool UsesLocalRainVisuals() const override { return false; }
};
