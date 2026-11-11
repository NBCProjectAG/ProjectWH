#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "WHBansheeCursedRain.generated.h"

class AWHMonsterCharacterBase;
class ACharacter;
class UAnimMontage;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class AWHBansheeCursedRain;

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
    // 다음 디버프 연결용 검사 간격. 현재는 진입·이탈·유지 알림만 보내며 피해나 능력치를 바꾸지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain", meta=(ClampMin="0.05", Units="s")) float TargetCheckInterval = .1f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Banshee|Cursed Rain") TSubclassOf<AWHBansheeCursedRain> RainClass;
    UWHBansheeCursedRainComponent();
    bool CanCast(const AWHMonsterCharacterBase* Monster, const AActor* Target) const;
    double NextCastTime = 0.;
    // 한 밴시가 자기 장판을 겹쳐서 계속 만드는 것은 막는다. 여러 밴시는 각각 관리한다.
    TWeakObjectPtr<AWHBansheeCursedRain> ActiveRain;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FWHCursedRainTargetEvent, ACharacter*, Target);

// 서버는 범위와 수명을 관리하고 클라이언트는 같은 시각으로 연출한다.
// 다음 작업에서는 이 액터의 서버 전용 알림에 디버프·좀비 강화 처리를 붙이면 된다.
UCLASS(Blueprintable)
class PROJECTWH_API AWHBansheeCursedRain : public AActor
{
    GENERATED_BODY()
public:
    AWHBansheeCursedRain();
    void Initialize(const UWHBansheeCursedRainComponent* Settings);
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UFUNCTION(BlueprintPure, Category="Banshee|Cursed Rain") bool IsTargetInRange(ACharacter* Target) const;
    // 플레이어와 몬스터 모두 알림 대상. 적·아군 구분과 효과 선택은 다음 디버프 작업에서 결정한다.
    UPROPERTY(BlueprintAssignable, Category="Banshee|Cursed Rain") FWHCursedRainTargetEvent OnTargetEntered;
    UPROPERTY(BlueprintAssignable, Category="Banshee|Cursed Rain") FWHCursedRainTargetEvent OnTargetExited;
    UPROPERTY(BlueprintAssignable, Category="Banshee|Cursed Rain") FWHCursedRainTargetEvent OnTargetPulse;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Banshee|Cursed Rain") float Radius = 400.f;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Banshee|Cursed Rain") float Duration = 8.f;
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    UPROPERTY(Replicated) double StartedAt = -1.;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Visuals;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;
    float MaxGroundHeightDifference = 120.f;
    float CheckInterval = .1f;
    double NextCheck = 0.;
    TSet<TWeakObjectPtr<ACharacter>> Targets;
    void UpdateTargets();
};
