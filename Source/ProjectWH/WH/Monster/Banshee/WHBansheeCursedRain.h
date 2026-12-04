#pragma once
#include "CoreMinimal.h"
#include "WHBansheeHandprintSettings.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "WHBansheeCursedRain.generated.h"

class AWHMonsterCharacterBase;
class ACharacter;
class UAnimMontage;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class AWHBansheeCursedRain;
class AWHBansheeRainLegWrap;

// 밴시 BP의 CursedRain에서 조절한다. 생성 순간의 대상 발밑에 고정되며 따라다니지 않는다.
UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHBansheeCursedRainComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비", meta=(DisplayName="스킬 사용", ToolTip="켜면 검은 비를 시전할 수 있습니다.")) bool bEnabled = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비", meta=(DisplayName="밴시 시전 몽타주", ToolTip="밴시가 사용하는 몽타주입니다. 리치는 리치 컴포넌트의 지팡이 시전 모션을 사용합니다.")) TObjectPtr<UAnimMontage> CastMontage;
    // 원의 반지름. 400이면 지름 8m이며 연출과 대상 판정이 같은 값을 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비", meta=(ClampMin="50", Units="cm", DisplayName="장판 반경", ToolTip="장판 중심에서 가장자리까지의 거리입니다. 800cm이면 반경 8m입니다.")) float Radius = 400.f;
    // 비가 생성된 순간부터 사라질 때까지의 시간. 캐스팅 모션 길이와는 별개다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비", meta=(ClampMin="1", Units="s", DisplayName="장판 지속시간", ToolTip="장판이 생긴 뒤 비가 그칠 때까지의 시간입니다.")) float Duration = 8.f;
    // 원본 몽타주 시간 기준 발동 시점. 재생속도를 바꾸면 타이머도 같이 조절된다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비", meta=(ClampMin="0", Units="s", DisplayName="장판 생성 시점", ToolTip="시전 모션에서 대상의 발밑에 장판을 생성하는 시점입니다.")) float ReleaseTime = .9f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비", meta=(ClampMin="0.1", DisplayName="시전 모션 재생 속도", ToolTip="1은 원래 속도이며 2는 두 배 빠르게 재생합니다.")) float CastPlayRate = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비", meta=(ClampMin="0.1", Units="s", DisplayName="재사용 대기시간", ToolTip="검은 비를 다시 시전할 수 있을 때까지의 시간입니다.")) float Cooldown = 12.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비", meta=(ClampMin="50", Units="cm", DisplayName="시전 사거리", ToolTip="시전자와 대상 사이에 허용되는 최대 수평 거리입니다.")) float CastRange = 1200.f;
    // 발밑 높이를 비교해서 위층·아래층 캐릭터를 제외한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비", meta=(ClampMin="0", Units="cm", DisplayName="허용 높이 차이", ToolTip="장판과 대상의 발밑 높이 차이가 이 값보다 크면 대상에서 제외합니다.")) float MaxGroundHeightDifference = 120.f;
    // 범위 검사와 저주 갱신 간격. 실제 디버프 적용은 서버에서만 처리한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비", meta=(ClampMin="0.05", Units="s", DisplayName="대상 확인 간격", ToolTip="서버가 장판 안팎의 대상을 확인하고 저주를 갱신하는 간격입니다.")) float TargetCheckInterval = .1f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비", meta=(DisplayName="장판 액터 클래스", ToolTip="시전할 때 대상의 발밑에 생성할 검은 비 액터입니다.")) TSubclassOf<AWHBansheeCursedRain> RainClass;
    // 처음 두 팔에서 시작해 오래 머물수록 추가된다. 실제 이동을 막지 않는 연출 개수다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비|망자의 손", meta=(ClampMin="2", ClampMax="16", DisplayName="다리를 붙잡는 최대 손 개수", ToolTip="대상 한 명의 다리를 동시에 붙잡는 손의 최대 개수입니다.")) int32 MaxGraspArms = 10;
    // 범위 안에서 이 시간마다 팔 하나를 추가한다. 이탈 후 다시 들어오면 처음부터 시작한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비|망자의 손", meta=(ClampMin="0.2", Units="s", DisplayName="손 추가 간격", ToolTip="장판에 계속 머무를 때 손이 추가되는 간격입니다. 저주 단계도 이 간격에 맞춰 올라갑니다.")) float GraspArmInterval = .8f;
    // 기존 다리 팔에 더해 붙이는 상체 팔 수. 두 번째 묶음부터 허리·팔에 두 개씩 추가한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비|망자의 손", meta=(ClampMin="0", ClampMax="4", DisplayName="상체를 붙잡는 추가 손 개수", ToolTip="다리에 붙는 손 외에 허리와 팔을 붙잡을 수 있는 손의 최대 개수입니다.")) int32 ExtraBodyGraspArms = 4;
    // 25면 이동속도 25% 감소다. 장판 진입 즉시 적용하며 점프 제한은 별도 설정을 따른다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비|저주", meta=(ClampMin="0", ClampMax="95", DisplayName="기본 이동속도 감소율(%)", ToolTip="장판에 들어왔을 때 적용하는 감소율입니다. 30이면 이동속도가 30% 감소합니다.")) float MoveSlowPercent = 25.f;
    // 처음 두 팔 이후 추가되는 팔 하나마다 감속을 더한다. 2.5면 2.5%p씩 증가한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비|저주", meta=(ClampMin="0", ClampMax="95", DisplayName="손 하나당 추가 감속(%p)", ToolTip="손이 하나 더 붙을 때 더하는 감소율입니다. 2.5이면 30%에서 32.5%가 됩니다.")) float SlowPerAdditionalArm = 2.5f;
    // 기본 감속을 포함한 최종 상한. 오래 붙잡혀도 이 값 이상 느려지지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비|저주", meta=(ClampMin="0", ClampMax="95", DisplayName="최대 이동속도 감소율(%)", ToolTip="기본 감속과 손에 의한 추가 감속을 합한 상한입니다.")) float MaxMoveSlowPercent = 40.f;
    // 점프만 막는다. 이미 공중인 대상은 강제로 떨어뜨리지 않고 회피는 허용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비|저주", meta=(DisplayName="점프 차단", ToolTip="켜면 저주가 유지되는 동안 점프를 막습니다.")) bool bBlockJump = true;
    // 0은 암전 없음, 1은 가장자리 완전 암전. 걸린 플레이어의 화면에만 적용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비|저주", meta=(ClampMin="0",ClampMax="1", DisplayName="시야 어두움 정도", ToolTip="0이면 암전 효과를 끄고 1이면 화면 가장자리가 가장 어두워집니다.")) float VisionDarkness = .85f;
    // 1단계 가장자리 손자국 개수다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비|저주|화면 손자국", meta=(ClampMin="0", ClampMax="16", DisplayName="1단계 가장자리 손자국 수", ToolTip="1단계에서 화면 가장자리에 표시할 개수입니다.")) int32 OuterHandprintCount = 8;
    // 2단계에서 중간 띠에 추가하는 개수다. 누적 개수가 아니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비|저주|화면 손자국", meta=(ClampMin="0", ClampMax="16", DisplayName="2단계 중간 손자국 추가 수", ToolTip="2단계에 들어갈 때 화면 중간 띠에 추가할 개수입니다.")) int32 MiddleHandprintCount = 4;
    // 3단계에서 안쪽 띠에 추가하는 개수다. 중앙 보호 영역은 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비|저주|화면 손자국", meta=(ClampMin="0", ClampMax="16", DisplayName="3단계 안쪽 손자국 추가 수", ToolTip="3단계에 들어갈 때 화면 중앙 가까이에 추가할 개수입니다.")) int32 InnerHandprintCount = 4;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비|저주|화면 손자국", meta=(DisplayName="손자국 모양과 배치", ToolTip="화면에 나타나는 손자국의 크기와 진하기 및 단계별 위치를 설정합니다.")) FWHBansheeHandprintStyle HandprintStyle;
    static float CalculateArmSlow(float Seconds, float Interval, int32 LegLimit, int32 BodyLimit, float Base, float PerArm, float Maximum);
    // 15면 기존에 받던 피해의 1.15배다. 방어력 수치 자체를 깎는 효과는 아니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비|저주", meta=(ClampMin="0", ClampMax="500", DisplayName="받는 피해 증가율(%)", ToolTip="저주에 걸린 대상이 추가로 받는 피해 비율입니다. 15이면 기존 피해의 1.15배입니다.")) float DamageTakenIncreasePercent = 15.f;
    // 이탈 또는 장판 종료 후 남는 시간. 재진입하면 잔류 타이머를 취소하고 다음 이탈 때 다시 센다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="검은 비|저주", meta=(ClampMin="0", Units="s", DisplayName="이탈 후 저주 유지시간", ToolTip="범위를 벗어나거나 장판이 끝난 뒤 저주가 남는 시간입니다. 손의 당김은 이탈 즉시 멈춥니다.")) float DebuffLingerDuration = 3.f;
    UWHBansheeCursedRainComponent();
    bool CanCast(const AWHMonsterCharacterBase* Monster, const AActor* Target) const;
    bool CanTargetForCast(const AWHMonsterCharacterBase* Monster, const AActor* Target) const;
    AWHBansheeCursedRain* SpawnAtTarget(AWHMonsterCharacterBase* Caster, AActor* Target, float HandPullSpeed = 0.f);
    double NextCastTime = 0.;
    // 한 밴시가 자기 장판을 겹쳐서 계속 만드는 것은 막는다. 여러 밴시는 각각 관리한다.
    TWeakObjectPtr<AWHBansheeCursedRain> ActiveRain;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FWHCursedRainTargetEvent, ACharacter*, Target);

// 서버는 범위와 수명을 관리하고 클라이언트는 같은 시각으로 연출한다.
// 플레이어에게 이속 감소·받는 피해 증가를 적용한다. 몬스터 강화는 별도 알림에 연결한다.
UCLASS(Blueprintable)
class PROJECTWH_API AWHBansheeCursedRain : public AActor
{
    GENERATED_BODY()
public:
    AWHBansheeCursedRain();
    void Initialize(const UWHBansheeCursedRainComponent* Settings, float HandPullSpeed = 0.f);
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Lich|Black Rain") float FirstHandPullSpeed = 0.f;
    // 클라이언트 연출만 사용하는 범위 확인. 이동·회피 상태는 변경하지 않는다.
    virtual FVector ConstrainHandAnchor(const FVector& Anchor, const FVector& Feet) const;
    bool IsLegWrapActiveFor(ACharacter* Target) const;
    bool IsWrapLifetimeActive() const;
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UFUNCTION(BlueprintPure, Category="Banshee|Cursed Rain") virtual bool IsTargetInRange(ACharacter* Target) const;
    // 플레이어와 몬스터 모두 알림 대상. 적·아군 구분과 효과 선택은 다음 디버프 작업에서 결정한다.
    UPROPERTY(BlueprintAssignable, Category="Banshee|Cursed Rain") FWHCursedRainTargetEvent OnTargetEntered;
    UPROPERTY(BlueprintAssignable, Category="Banshee|Cursed Rain") FWHCursedRainTargetEvent OnTargetExited;
    UPROPERTY(BlueprintAssignable, Category="Banshee|Cursed Rain") FWHCursedRainTargetEvent OnTargetPulse;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Banshee|Cursed Rain") float Radius = 400.f;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Banshee|Cursed Rain") float Duration = 8.f;
    UPROPERTY(Replicated) int32 MaxGraspArms = 10;
    UPROPERTY(Replicated) float GraspArmInterval = .8f;
    UPROPERTY(Replicated) int32 ExtraBodyGraspArms = 4;
protected:
    float GroundHeightTolerance() const { return MaxGroundHeightDifference; }
    virtual bool AreDropsFalling(float RainAge) const { return RainAge < Duration; }
    virtual float WadingSurfaceZ() const;
    virtual bool UsesLocalRainVisuals() const { return true; }
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    float MoveSlowPercent=25.f,DamageTakenIncreasePercent=15.f,DebuffLingerDuration=3.f;
    UPROPERTY(Replicated) double StartedAt = -1.;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Visuals;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;
    float MaxGroundHeightDifference = 120.f;
    float CheckInterval = .1f;
    double NextCheck = 0.;
    TSet<TWeakObjectPtr<ACharacter>> Targets;
    // 서버에서 대상별 체류 시간을 센다. 연출 액터가 없는 전용 서버도 같은 팔 누적 규칙을 사용한다.
    TMap<TWeakObjectPtr<ACharacter>,double> TargetEnteredAt;
    float SlowPerAdditionalArm=2.5f,MaxMoveSlowPercent=40.f;
    bool bBlockJump=true;float VisionDarkness=.85f;
    FIntVector HandprintCounts=FIntVector(8,4,4);
    FWHBansheeHandprintStyle HandprintStyle;
    void UpdateTargets();
    UPROPERTY() TObjectPtr<class UAudioComponent> RainBedAudio;
    UPROPERTY() TObjectPtr<class USoundWave> HandCatchSound;
    bool bLichRainAudio = false;
    void UpdateLegWraps();
    struct FFootSplash
    {
        FVector Position = FVector::ZeroVector;
        double Start = -1.;
        float Strength = 1.f;
        float Angle = 0.f;
    };
    FFootSplash FootSplashes[4];
    int32 NextSplash = 0;
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> SplashMesh;
    UPROPERTY() TObjectPtr<UMaterialInterface> SplashMaterial;
    void StartFootSplash(ACharacter* Player);
    void RenderFootSplashes();
    void UpdateWadingSteps();
    UPROPERTY() TArray<TObjectPtr<class USoundWave>> WadingSounds;
    TWeakObjectPtr<ACharacter> WadingPlayer;
    FVector PreviousWadingLocation = FVector::ZeroVector;
    float WadingDistance = 0.f;
    int32 NextWadingSound = 0;
    double NextVisualCheck=0.;
    TMap<TWeakObjectPtr<ACharacter>,TWeakObjectPtr<AWHBansheeRainLegWrap>> LegWraps;
};
