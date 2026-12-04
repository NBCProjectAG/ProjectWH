#pragma once
#include "CoreMinimal.h"
#include "WH/Monster/Boss/Lich/AI/WHLichCombatAI.h"
#include "WHLichScythe.generated.h"

USTRUCT()
struct FWHScytheCast
{
    GENERATED_BODY()
    UPROPERTY() double Start = -1.;
    UPROPERTY() FVector_NetQuantize10 Origin = FVector::ZeroVector;
    UPROPERTY() bool bReverse = false;
    UPROPERTY() float Yaw = 0.f;
};

UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent, DisplayName="망령의 낫"))
class PROJECTWH_API UWHLichScythe : public UWHLichPlannedSkill
{
    GENERATED_BODY()
public:
    UWHLichScythe();
    UPROPERTY(EditDefaultsOnly, Category="망령의 낫", meta=(DisplayName="예고 시간",ToolTip="낫의 공격 경로가 표시되고 베기가 시작될 때까지의 시간입니다.", ClampMin=".1", Units="s")) float Warning=.8f;
    UPROPERTY(EditDefaultsOnly, Category="망령의 낫", meta=(DisplayName="베기 시간",ToolTip="낫날이 예고된 호를 따라 가로지르는 시간입니다.", ClampMin=".1", Units="s")) float Sweep=.55f;
    UPROPERTY(EditDefaultsOnly, Category="망령의 낫", meta=(DisplayName="공격 후 빈틈",ToolTip="낫을 휘두른 뒤 해당 행동을 종료하기까지의 회복 시간입니다.", ClampMin=".1", Units="s")) float Recovery=.85f;
    UPROPERTY(EditDefaultsOnly, Category="망령의 낫", meta=(DisplayName="베기 각도",ToolTip="공중의 낫이 회전하며 쓸고 지나가는 전체 각도입니다.", ClampMin="1", ClampMax="220")) float Arc=160.f;
    UPROPERTY(EditDefaultsOnly, Category="망령의 낫", meta=(DisplayName="재사용 대기 시간",ToolTip="이 패턴을 다시 선택하기 전까지의 최소 시간입니다.", ClampMin=".1", Units="s")) float Cooldown=10.f;
    UPROPERTY(EditDefaultsOnly, Category="망령의 낫", meta=(DisplayName="적중 피해 줄",ToolTip="낫날의 궤적에 닿은 대상에게 적용할 타격 표(DT_WHDamage) 줄. 피해 = 리치 공격력 × 줄 계수")) FName DamageId=TEXT("Lich_Scythe");
    UPROPERTY(EditDefaultsOnly, Category="망령의 낫", meta=(DisplayName="발사 지시 모션",ToolTip="리치가 공중의 낫에 베기를 지시할 때 재생합니다.")) TObjectPtr<class UAnimSequence> Motion;
    UPROPERTY(EditDefaultsOnly, Category="망령의 낫", meta=(DisplayName="낫날 재질",ToolTip="소환한 낫의 날 표면에 사용하는 재질입니다.")) TObjectPtr<class UMaterialInterface> BladeMaterial;
    UPROPERTY(EditDefaultsOnly, Category="망령의 낫", meta=(DisplayName="공중 낫 크기 배율",ToolTip="공중에 소환하는 낫의 기본 크기에 곱하는 값입니다.", ClampMin="0.25", ClampMax="5")) float WeaponScale=2.2f;
    UPROPERTY(EditDefaultsOnly, Category="망령의 낫", meta=(DisplayName="베기 바닥 경고 재질",ToolTip="베기 전 낫날의 경로를 바닥에 표시하는 재질입니다.")) TObjectPtr<class UMaterialInterface> GroundMaterial;
    virtual bool CanPlanFor_Implementation(APawn* Target) const override;
    virtual bool StartSkill_Implementation(APawn* Target) override;
    virtual bool IsSkillRunning_Implementation() const override {return Cast.Start>=0.;}
    virtual void CancelSkill_Implementation() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    virtual void BeginPlay() override;
    virtual void TickComponent(float Dt,ELevelTick Tick,FActorComponentTickFunction* Fn) override;
    UPROPERTY(ReplicatedUsing=Refresh) FWHScytheCast Cast;
    UFUNCTION() void Refresh();
    UPROPERTY(Transient) TObjectPtr<class UProceduralMeshComponent> Blade;
    UPROPERTY(Transient) TObjectPtr<class UWHLichOrbCast> Spells;

    TSet<TWeakObjectPtr<AActor>> Struck;
    double ReadyAt=0.;
    float LastPhase=0.f;
    double Clock() const;
    FTransform WeaponPose(float Phase,float Growth) const;
    UPROPERTY(Transient) TObjectPtr<class UDecalComponent> GroundWarning;
    void ShowGroundWarning();
    void DrawBlade(float Phase,float Growth);
    void HitSweep(float From,float To);
};





