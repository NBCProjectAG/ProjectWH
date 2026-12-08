#pragma once
#include "CoreMinimal.h"
#include "WHBansheeHandprintSettings.h"
#include "Components/ActorComponent.h"
#include "GameplayEffect.h"
#include "Blueprint/UserWidget.h"
#include "WHBansheeRainDebuff.generated.h"

class ACharacter;
class UAbilitySystemComponent;

// 걸린 플레이어의 로컬 화면에만 추가한다. 입력을 가로채지 않고 중앙 시야는 남겨둔다.
UCLASS(Transient)
class PROJECTWH_API UWHBansheeRainVisionWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    UWHBansheeRainVisionWidget(const FObjectInitializer& Initializer);
    UPROPERTY() TObjectPtr<class UTexture2D> HandprintTexture;
    float Darkness=.85f;
    FWHBansheeHandprintStyle HandprintStyle;
    virtual void NativeConstruct() override;
    // 저주 단계마다 가장자리 8개, 중간 4개, 안쪽 4개를 추가한다.
    void SetStage(int32 Stage,const FIntVector& Counts);
    void AddStagePrint(int32 Band,int32 Index);
    int32 GetPrintCount() const;
    void SetRelease(double ServerStarted,float Duration,double ServerNow);
    float GetReleaseProgress() const;
private:
    struct FGripPrint { FVector2f Center; float Height,Angle,Opacity; double Born; bool bMirror; double ReleaseAt=-1.; float ReleaseDuration=3.f,ReleaseOrder=0.f; int32 Seed=0,Band=0; };
    TArray<FGripPrint> Prints;
    FIntVector StageCounts=FIntVector(8,4,4);
    double LastServerRelease=-1.,VignetteReleaseAt=-1.;
    float VignetteReleaseDuration=3.f;
public:
    virtual int32 NativePaint(const FPaintArgs& Args,const FGeometry& Geometry,const FSlateRect& CullingRect,FSlateWindowElementList& Elements,int32 Layer,const FWidgetStyle& Style,bool bParentEnabled) const override;
};

// 플레이어의 기존 MoveSpeed와 DamageTakenMultiplier를 사용한다.
UCLASS()
class PROJECTWH_API UWHBansheeRainDebuffEffect : public UGameplayEffect
{
    GENERATED_BODY()
public:
    UWHBansheeRainDebuffEffect();
};

// 몬스터 폴더에서 관리하는 대상별 저주 상태다. 서버만 만들고 실제 수치는 기존 ASC가 복제한다.
// 여러 장판이 겹쳐도 곱해서 쌓지 않고, 남아 있는 효과 중 가장 강한 수치를 각각 적용한다.
UCLASS(Transient)
class PROJECTWH_API UWHBansheeRainDebuffComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHBansheeRainDebuffComponent();
    static void Apply(ACharacter* Target,AActor* Source,float SlowPercent,float TakenPercent,float Linger,bool bBlockJump=false,float Darkness=0.f,int32 Stage=1,const FIntVector& Counts=FIntVector(8,4,4),const FWHBansheeHandprintStyle& Style=FWHBansheeHandprintStyle());
    static void Leave(ACharacter* Target,AActor* Source);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    // 디버그 확인용. 다른 플레이어에게는 소유자 전용 상태를 보내지 않는다.
    UPROPERTY(ReplicatedUsing=OnRep_Control, BlueprintReadOnly, Category="Banshee|Debuff") bool bJumpBlocked=false;
    UPROPERTY(ReplicatedUsing=OnRep_Control, BlueprintReadOnly, Category="Banshee|Debuff") float VisionDarkness=0.f;
    UPROPERTY(ReplicatedUsing=OnRep_Control, BlueprintReadOnly, Category="Banshee|Debuff") FIntVector VisionHandprintCounts=FIntVector(8,4,4);
    UPROPERTY(ReplicatedUsing=OnRep_Control, BlueprintReadOnly, Category="Banshee|Debuff") FWHBansheeHandprintStyle VisionHandprintStyle;
    UFUNCTION(BlueprintPure, Category="Banshee|Debuff") bool HasLocalVision() const { return VisionWidget!=nullptr; }
    // 이탈 시간을 소유자에게만 보낸다. 디버프는 유지하면서 자국은 즉시 서서히 흩어진다.
    UPROPERTY(ReplicatedUsing=OnRep_Control, BlueprintReadOnly, Category="Banshee|Debuff") double VisionReleaseStarted=-1.;
    UPROPERTY(ReplicatedUsing=OnRep_Control, BlueprintReadOnly, Category="Banshee|Debuff") float VisionReleaseDuration=3.f;
    UFUNCTION(BlueprintPure, Category="Banshee|Debuff") float GetLocalReleaseProgress() const { return VisionWidget?VisionWidget->GetReleaseProgress():0.f; }
    UPROPERTY(ReplicatedUsing=OnRep_Control, BlueprintReadOnly, Category="Banshee|Debuff") int32 VisionStage=0;
    UFUNCTION(BlueprintPure, Category="Banshee|Debuff") int32 GetLocalHandprintCount() const { return VisionWidget?VisionWidget->GetPrintCount():0; }
    virtual void TickComponent(float Delta,ELevelTick TickType,FActorComponentTickFunction* Function) override;
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    struct FExposure
    {
        float Slow=0.f, Taken=0.f, Linger=3.f, Darkness=0.f;
        int32 Stage=1;
        FIntVector Counts=FIntVector(8,4,4);
        FWHBansheeHandprintStyle Style;
        bool bBlockJump=false;
        double Expires=-1.; // 음수면 아직 장판 안이다. 이탈 순간부터 잔류 시간을 센다.
    };
    TMap<TWeakObjectPtr<AActor>,FExposure> Exposures;
    TWeakObjectPtr<UAbilitySystemComponent> ASC;
    FActiveGameplayEffectHandle Effect;
    FActiveGameplayEffectHandle StatusEffect;
    float AppliedSlow=-1.f, AppliedTaken=-1.f;
    UPROPERTY(Transient) TObjectPtr<UWHBansheeRainVisionWidget> VisionWidget;
    bool bSavedJump=false,bPreviousJumpAllowed=true;
    UFUNCTION() void OnRep_Control();
    void ApplyControl();
    void RestoreControl();
    void SetControl(bool bJump,float Darkness);
    void Refresh();
    void ClearEffect();
    void SetStatusIcon(bool bShow);
};
