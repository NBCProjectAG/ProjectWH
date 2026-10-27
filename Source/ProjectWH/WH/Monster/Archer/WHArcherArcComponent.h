#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "WHArcherArcComponent.generated.h"

class UAnimMontage;
class UAnimSequence;
class USceneComponent;

// 궁수 전용 곡사 설정. 직사 BP와 화살의 기존 피해 처리는 그대로 사용한다.
// 직사 경로가 막힌 경우에만 높은 궤적을 찾으며, 천장까지 막혀 있으면 사격하지 않는다.
UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHArcherArcComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHArcherArcComponent();
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Archer|Arc") bool bEnableArc = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Archer|Arc") TObjectPtr<UAnimMontage> ArcMontage;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Archer|Arc") TSubclassOf<AActor> ArrowClass;
    // 45도부터 시작하고 장애물·높이 차이에 따라 위로 더 들어 올릴 수 있는 상한.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Archer|Arc", meta=(ClampMin="25",ClampMax="80")) float ArcAngle = 45.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Archer|Arc", meta=(ClampMin="25",ClampMax="80")) float MaxArcAngle = 65.f;
    // 높이 차이를 포함한 발사 속도 상한. 먼 목표나 높은 층을 무제한으로 맞히지 않게 제한.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Archer|Arc", meta=(ClampMin="100",Units="cm/s")) float MaxLaunchSpeed = 3000.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Archer|Arc", meta=(ClampMin="0",Units="cm")) float MinArcDistance = 300.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Archer|Arc", meta=(ClampMin="1",Units="cm")) float MaxArcDistance = 1500.f;
    // 기존 직사와 같은 착탄 편차. 발사 직전 한 번 정하고 비행 중에는 목표를 따라가지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Archer|Arc", meta=(ClampMin="0",Units="cm")) float AimSpread = 30.f;
    // 이미 보던 상대가 가려진 뒤 곡사로 대응할 수 있는 시간. 처음부터 벽 뒤 상대를 찾아내지는 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Archer|Arc", meta=(ClampMin="0",Units="s")) float SightMemorySeconds = 3.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Archer|Arc", meta=(ClampMin="0",Units="s")) float ArcCooldown = 2.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Archer|Arc") bool bDrawArcPath = false;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Monster|Archer|Arc") bool bArcActive = false;

    // 0=발사 불가, 1=기존 직사, 2=곡사. 실제 화살 크기로 경로를 검사한다.
    UFUNCTION(BlueprintCallable, Category="Monster|Archer|Arc") int32 ChooseShot(AActor* Target) const;
    bool CanKeepOccludedTarget(AActor* Target) const;
    UFUNCTION(BlueprintCallable, Category="Monster|Archer|Arc") bool BeginArc(AActor* Target);
    UFUNCTION(BlueprintCallable, Category="Monster|Archer|Arc") void CancelArc();
    void LockAim();
    void ReleaseArrow();
    bool DidReleaseArrow() const { return bReleased; }
    static bool SolveVelocity(const FVector& Start,const FVector& End,float Gravity,float Angle,float SpeedLimit,FVector& Velocity);
    // 별도 곡사 몽타주에 복제한 모션과 전용 발사 알림 연결. 기존 직사 에셋은 수정하지 않는다.
    UFUNCTION(BlueprintCallable, Category="Monster|Archer|Arc")
    static bool PrepareArcMontage(UAnimMontage* Montage,UAnimSequence* Load,UAnimSequence* Aim,UAnimSequence* Fire);
protected:
    virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    USceneComponent* FindSpawnPoint() const;
    bool FindArc(AActor* Target,const FVector& End,FVector& Velocity) const;
    bool IsPathClear(AActor* Target,const FVector& Start,const FVector& End,const FVector& Velocity,float Gravity) const;
    float GetArrowGravity() const;
    float GetArrowRadius() const;
    void SetAiming(bool Value);
    UFUNCTION(NetMulticast,Reliable) void MulticastArc(bool bStart);
    TWeakObjectPtr<AActor> ArcTarget;
    TWeakObjectPtr<AActor> LastVisibleTarget;
    FVector LockedAim = FVector::ZeroVector;
    double LastVisibleTime = -1.e9;
    double NextArcTime = 0.;
    bool bLocked = false;
    bool bReleased = false;
};

// 몽타주 시각 기준으로 목표 고정·발사. 거리별 조준 속도가 바뀌어도 화살과 손이 어긋나지 않는다.
UCLASS(meta=(DisplayName="WH Archer Arc Shot"))
class PROJECTWH_API UWHAnimNotify_ArcherArcShot : public UAnimNotify
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, Category="Monster|Archer|Arc") bool bRelease = false;
    virtual void Notify(USkeletalMeshComponent* Mesh,UAnimSequenceBase* Animation,const FAnimNotifyEventReference& EventReference) override;
};

// 곡사는 거리마다 발사 속도가 달라지므로 서버가 정한 속도를 원격 화살에도 전달한다.
// 기존 직사 화살의 자식 BP에만 추가해서 직사의 이동 설정은 유지한다.
UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHArcherArcFlightComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHArcherArcFlightComponent();
    void SetLaunchVelocity(const FVector& Velocity);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void BeginPlay() override;
private:
    UPROPERTY(ReplicatedUsing=ApplyLaunchVelocity) FVector LaunchVelocity=FVector::ZeroVector;
    UFUNCTION() void ApplyLaunchVelocity();
};
