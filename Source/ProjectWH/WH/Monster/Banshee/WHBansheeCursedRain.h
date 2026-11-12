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
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain") bool bEnabled = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain") TObjectPtr<UAnimMontage> CastMontage;
    // 원의 반지름. 400이면 지름 8m이며 연출과 대상 판정이 같은 값을 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain", meta=(ClampMin="50", Units="cm")) float Radius = 400.f;
    // 비가 생성된 순간부터 사라질 때까지의 시간. 캐스팅 모션 길이와는 별개다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain", meta=(ClampMin="1", Units="s")) float Duration = 8.f;
    // 원본 몽타주 시간 기준 발동 시점. 재생속도를 바꾸면 타이머도 같이 조절된다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain", meta=(ClampMin="0", Units="s")) float ReleaseTime = .9f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain", meta=(ClampMin="0.1")) float CastPlayRate = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain", meta=(ClampMin="0.1", Units="s")) float Cooldown = 12.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain", meta=(ClampMin="50", Units="cm")) float CastRange = 1200.f;
    // 발밑 높이를 비교해서 위층·아래층 캐릭터를 제외한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain", meta=(ClampMin="0", Units="cm")) float MaxGroundHeightDifference = 120.f;
    // 범위 검사와 저주 갱신 간격. 실제 디버프 적용은 서버에서만 처리한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain", meta=(ClampMin="0.05", Units="s")) float TargetCheckInterval = .1f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain") TSubclassOf<AWHBansheeCursedRain> RainClass;
    // 처음 두 팔에서 시작해 오래 머물수록 추가된다. 실제 이동을 막지 않는 연출 개수다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain|Leg Wrap", meta=(ClampMin="2", ClampMax="16")) int32 MaxGraspArms = 10;
    // 범위 안에서 이 시간마다 팔 하나를 추가한다. 이탈 후 다시 들어오면 처음부터 시작한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain|Leg Wrap", meta=(ClampMin="0.2", Units="s")) float GraspArmInterval = .8f;
    // 기존 다리 팔에 더해 붙이는 상체 팔 수. 두 번째 묶음부터 허리·팔에 두 개씩 추가한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain|Leg Wrap", meta=(ClampMin="0", ClampMax="4")) int32 ExtraBodyGraspArms = 4;
    // 25면 이동속도 25% 감소다. 장판 진입 즉시 적용하며 점프 제한은 별도 설정을 따른다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain|Debuff", meta=(ClampMin="0", ClampMax="95")) float MoveSlowPercent = 25.f;
    // 처음 두 팔 이후 추가되는 팔 하나마다 감속을 더한다. 2.5면 2.5%p씩 증가한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain|Debuff", meta=(ClampMin="0", ClampMax="95")) float SlowPerAdditionalArm = 2.5f;
    // 기본 감속을 포함한 최종 상한. 오래 붙잡혀도 이 값 이상 느려지지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain|Debuff", meta=(ClampMin="0", ClampMax="95")) float MaxMoveSlowPercent = 40.f;
    // 점프만 막는다. 이미 공중인 대상은 강제로 떨어뜨리지 않고 회피는 허용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain|Debuff") bool bBlockJump = true;
    // 0은 암전 없음, 1은 가장자리 완전 암전. 걸린 플레이어의 화면에만 적용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain|Debuff", meta=(ClampMin="0",ClampMax="1")) float VisionDarkness = .85f;
    // 1단계 가장자리 손자국 개수다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain|Debuff|Handprints", meta=(ClampMin="0", ClampMax="16")) int32 OuterHandprintCount = 8;
    // 2단계에서 중간 띠에 추가하는 개수다. 누적 개수가 아니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain|Debuff|Handprints", meta=(ClampMin="0", ClampMax="16")) int32 MiddleHandprintCount = 4;
    // 3단계에서 안쪽 띠에 추가하는 개수다. 중앙 보호 영역은 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain|Debuff|Handprints", meta=(ClampMin="0", ClampMax="16")) int32 InnerHandprintCount = 4;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain|Debuff|Handprints") FWHBansheeHandprintStyle HandprintStyle;
    static float CalculateArmSlow(float Seconds, float Interval, int32 LegLimit, int32 BodyLimit, float Base, float PerArm, float Maximum);
    // 15면 기존에 받던 피해의 1.15배다. 방어력 수치 자체를 깎는 효과는 아니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain|Debuff", meta=(ClampMin="0", ClampMax="500")) float DamageTakenIncreasePercent = 15.f;
    // 이탈 또는 장판 종료 후 남는 시간. 재진입하면 잔류 타이머를 취소하고 다음 이탈 때 다시 센다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain|Debuff", meta=(ClampMin="0", Units="s")) float DebuffLingerDuration = 3.f;
    UWHBansheeCursedRainComponent();
    bool CanCast(const AWHMonsterCharacterBase* Monster, const AActor* Target) const;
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
    void Initialize(const UWHBansheeCursedRainComponent* Settings);
    // 클라이언트 연출만 사용하는 범위 확인. 이동·회피 상태는 변경하지 않는다.
    bool IsLegWrapActiveFor(ACharacter* Target) const;
    bool IsWrapLifetimeActive() const;
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UFUNCTION(BlueprintPure, Category="Banshee|Cursed Rain") bool IsTargetInRange(ACharacter* Target) const;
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
    void UpdateLegWraps();
    double NextVisualCheck=0.;
    TMap<TWeakObjectPtr<ACharacter>,TWeakObjectPtr<AWHBansheeRainLegWrap>> LegWraps;
};
