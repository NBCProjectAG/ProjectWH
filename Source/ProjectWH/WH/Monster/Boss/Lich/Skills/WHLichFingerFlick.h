#pragma once
#include "CoreMinimal.h"
#include "WH/Monster/Boss/Lich/AI/WHLichCombatAI.h"
#include "WHLichFingerFlick.generated.h"

UCLASS(ClassGroup=(Monster),meta=(BlueprintSpawnableComponent,DisplayName="왕의 딱밤"))
class PROJECTWH_API UWHLichFingerFlick : public UWHLichPlannedSkill
{
    GENERATED_BODY()
public:
    UWHLichFingerFlick();
    void ReleasePush(ACharacter* Character,const FVector& Tip,bool bInReach);
    UPROPERTY(EditDefaultsOnly,Category="왕의 딱밤",meta=(DisplayName="밀어내는 거리",ToolTip="적중 시 플레이어가 리치에게서 멀어지는 수평 거리입니다.",ClampMin="1",Units="cm")) float PushDistance=1000.f;
    UPROPERTY(EditDefaultsOnly,Category="왕의 딱밤",meta=(DisplayName="밀리는 시간",ToolTip="설정한 거리를 밀어내는 데 걸리는 시간입니다.",ClampMin=".05",Units="s")) float PushTime=.40f;
    UPROPERTY(EditDefaultsOnly,Category="왕의 딱밤",meta=(DisplayName="재사용 대기 시간",ToolTip="이 패턴을 다시 선택하기 전까지의 최소 시간입니다.",ClampMin=".1",Units="s")) float Cooldown=25.f;
    UPROPERTY(EditDefaultsOnly,Category="왕의 딱밤",meta=(DisplayName="딱밤 모션",ToolTip="손을 들어 손가락을 튕기는 시전 애니메이션입니다.")) TObjectPtr<class UAnimSequence> Motion;
    UPROPERTY(EditDefaultsOnly,Category="왕의 딱밤",meta=(DisplayName="손끝 섬광",ToolTip="손가락을 튕기는 순간 손끝에서 재생할 이펙트입니다.")) TObjectPtr<class UNiagaraSystem> Flash;
    UPROPERTY(EditDefaultsOnly,Category="왕의 딱밤",meta=(DisplayName="파열음",ToolTip="손가락을 튕기는 위치에서 재생할 스냅 소리입니다.")) TObjectPtr<class USoundBase> Crack;
    UPROPERTY(EditDefaultsOnly,Category="왕의 딱밤",meta=(DisplayName="넉백 적중음",ToolTip="딱밤이 적중해 밀어낼 때 대상 위치에서 재생할 소리입니다.")) TObjectPtr<class USoundBase> ImpactSound;
    UPROPERTY(EditDefaultsOnly,Category="왕의 딱밤",meta=(DisplayName="넉백 적중음 음량",ToolTip="넉백 소리의 음량 배율입니다. 0이면 들리지 않습니다.",ClampMin="0")) float ImpactVolume=.65f;
    UPROPERTY(EditDefaultsOnly,Category="왕의 딱밤",meta=(DisplayName="파공 테두리 재질",ToolTip="손끝에서 대상 방향으로 뻗는 공기 흐름에 입힐 재질입니다.")) TObjectPtr<class UMaterialInterface> PressureRim;
    UPROPERTY(EditDefaultsOnly, Category="왕의 딱밤|도주 블링크", meta=(DisplayName="도주 블링크 거리", ToolTip="2페이즈부터 근접 대응 시 플레이어에게서 벗어날 기본 거리입니다.", Units="cm", ClampMin="1"))
    float EscapeDistance = 600.f;
    virtual bool CanPlanFor_Implementation(APawn* Target) const override;
    virtual bool StartSkill_Implementation(APawn* Target) override;
    virtual bool IsSkillRunning_Implementation() const override { return StartTime>=0.; }
    virtual void CancelSkill_Implementation() override;
private:
    virtual void BeginPlay() override;
    virtual void TickComponent(float Dt,ELevelTick Tick,FActorComponentTickFunction* Fn) override;
    bool InReach(APawn* Target) const;
    UFUNCTION(NetMulticast,Unreliable) void PlaySnap(FVector_NetQuantize10 Location,FVector_NetQuantize10 Aim,bool bHit);
    UPROPERTY(Transient) TObjectPtr<class UWHLichOrbCast> Spells;
    TWeakObjectPtr<class ACharacter> Victim;
    double StartTime=-1., ReadyAt=0.;
    bool bReleased=false;
    UPROPERTY(Transient) TObjectPtr<UWHLichCombatAI> Combat;
    bool bEscaping=false;
};

UCLASS(NotBlueprintable,Transient)
class PROJECTWH_API AWHLichFlickPressure : public AActor
{
    GENERATED_BODY()
public:
    AWHLichFlickPressure();
    void Initialize(const FVector& Delta,UMaterialInterface* Rim);
    virtual void Tick(float Dt) override;
private:
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Air;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Edge;
    UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> AirMID;
    UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> EdgeMID;
    float Age=0.f;
    void UpdatePulse();
};
