#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHArrowFlightFeedbackComponent.generated.h"

class UNiagaraSystem;
class UNiagaraComponent;
class USoundBase;
class USoundAttenuation;
class UProjectileMovementComponent;

// 화살이 실제 생성됐을 때 발사음을 한 번 내고, 날아간 경로에 흰 잔상을 남긴다.
// 직사 화살 BP에 붙이면 자식인 곡사 화살에도 적용된다. 적중 후에는 피해 판정을 끝내고 바닥에 떨어뜨린다.
UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHArrowFlightFeedbackComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHArrowFlightFeedbackComponent();

    // 복제한 잔상을 원본 팩과 독립시킨다. 에디터에서 에셋 준비할 때만 사용한다.
    UFUNCTION(BlueprintCallable, Category="Monster|Arrow|Editor")
    static bool MakeTrailIndependent(UNiagaraSystem* System);

    // 화살 뒤를 따라가는 리본. 몬스터 VFX 폴더의 NS_ArcherArrowTrail을 지정한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Arrow|VFX") TObjectPtr<UNiagaraSystem> TrailSystem;
    // 잔상 두께(cm). 너무 굵게 잡으면 화살보다 마법 투사체처럼 보인다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Arrow|VFX", meta=(ClampMin="0.1")) float TrailWidth=3.5f;
    // 꼬리가 남는 시간(초). 화살 속도에 따라 실제 꼬리 길이도 달라진다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Arrow|VFX", meta=(ClampMin="0.01",ClampMax="1")) float TrailLifetime=0.12f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Arrow|VFX") FLinearColor TrailColor=FLinearColor(0.9f,0.9f,0.9f,1.f);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Arrow|VFX", meta=(ClampMin="0",ClampMax="1")) float TrailOpacity=0.75f;
    // 발사 실패 때는 화살 자체가 생기지 않으므로 이 소리도 재생하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Arrow|Sound") TObjectPtr<USoundBase> ReleaseSound;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Arrow|Sound") TObjectPtr<USoundAttenuation> SoundAttenuation;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Arrow|Sound", meta=(ClampMin="0")) float ReleaseVolume=0.7f;
protected:
    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    // 정지 이벤트와 삭제가 겹쳐도 잔상 정리는 한 번만 한다.
    UFUNCTION() void OnArrowStopped(const FHitResult& Hit);
    void StopTrail();
    void DropAfterImpact(float DeltaTime);
    UFUNCTION() void OnRep_Dropping();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UPROPERTY(ReplicatedUsing=OnRep_Dropping) bool bDropping=false;
    bool bStoppedOnHit=false;
    bool bWasFlying=false;
    FVector FlightVelocity=FVector::ZeroVector;
    FVector ImpactNormal=FVector::ZeroVector;
    FVector DropVelocity=FVector::ZeroVector;
    FVector SpinAxis=FVector::RightVector;
    FVector MeshCenterOffset=FVector::ZeroVector;
    float SpinRate=0.f;
    float HalfLength=25.f;
    float ShaftRadius=2.f;
    float SettleTime=0.f;
    bool bSettling=false;
    FQuat ContactRotation=FQuat::Identity;
    FQuat RestRotation=FQuat::Identity;
    FVector FloorPoint=FVector::ZeroVector;
    FVector FloorNormal=FVector::UpVector;
    UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> Trail;
    UPROPERTY(Transient) TObjectPtr<UProjectileMovementComponent> Movement;
    float FlightAge=0.f;
    bool bTrailStopped=false;
};


