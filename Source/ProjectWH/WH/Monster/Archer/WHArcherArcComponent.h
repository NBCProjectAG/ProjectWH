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
    // 이미 보던 상대의 사격 경로까지 막혔을 때 기억하는 시간. 곡사 경로가 열려 있으면 시간 제한 없이 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Archer|Arc", meta=(ClampMin="0",Units="s")) float SightMemorySeconds = 3.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Archer|Arc", meta=(ClampMin="0",Units="s")) float ArcCooldown = 2.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Archer|Arc") bool bDrawArcPath = false;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Monster|Archer|Arc") bool bArcActive = false;

    // 주변 고블린이 실제로 보고 있는 플레이어를 공유받는다. 공유받은 정보 자체는 다시 전파하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Archer|SharedSight") bool bEnableSharedSight = true;
    // 정보를 전달하는 고블린과 궁수 사이 거리(cm). 다른 방의 전투까지 끌어오지 않도록 제한한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Archer|SharedSight", meta=(ClampMin="0",Units="cm")) float SharedSightRadius = 1200.f;
    // 아무도 보지 못한 뒤 이 시간만 마지막 목격 위치로 사격. 이후 마지막 위치 조사로 넘긴다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Archer|SharedSight", meta=(ClampMin="0",Units="s")) float SharedSightMemory = 3.f;
    // 잠깐 가리는 물체 때문에 자세가 바뀌지 않도록, 사선이 연속으로 막혀 있어야 하는 시간.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Archer|Arc", meta=(ClampMin="0.05",Units="s")) float ShotSwitchDelay = .15f;
    AActor* FindSharedSightTarget();
    FVector GetShotAimLocation(AActor* Target) const;
    bool SwitchDirectToArc(AActor* Target,UAnimMontage* DirectMontage);
    void StopDirectAim(UAnimMontage* DirectMontage);

    // 0=발사 불가, 1=기존 직사, 2=곡사. 실제 화살 크기로 경로를 검사한다.
    UFUNCTION(BlueprintCallable, Category="Monster|Archer|Arc") int32 ChooseShot(AActor* Target) const;
    bool CanKeepOccludedTarget(AActor* Target) const;
    // 쿨타임과 무관하게 거리·장애물만 검사. 타깃 유지와 재발사 대기에 사용한다.
    bool HasArcPath(AActor* Target) const;
    // AI 시야로 실제 발견한 순간 기록. 컴포넌트 틱보다 먼저 시야를 잃어도 놓치지 않는다.
    void RememberVisibleTarget(AActor* Target);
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
    UFUNCTION(NetMulticast,Reliable) void MulticastArc(bool bStart,float StartPosition=0.f);
    UFUNCTION(NetMulticast,Reliable) void MulticastStopDirect(UAnimMontage* Montage);
    bool BeginArcAt(AActor* Target,float StartPosition);
    TWeakObjectPtr<AActor> SharedTarget;
    FVector SharedLocation = FVector::ZeroVector;
    double SharedTime = -1.e9;
    double NextShareScan = 0.;
    bool bSharedOnly = false;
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
