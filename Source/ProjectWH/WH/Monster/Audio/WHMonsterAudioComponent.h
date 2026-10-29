#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "WHMonsterAudioComponent.generated.h"

class USoundBase;
class USoundAttenuation;

// 같은 이벤트라도 몬스터 BP마다 소리와 크기를 다르게 지정한다.
USTRUCT(BlueprintType)
struct FWHMonsterSoundSetting
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sound") TObjectPtr<USoundBase> Sound;
    // 1이 원본 크기. 발소리는 작게, 충격파는 지면 타격보다 작게 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sound", meta=(ClampMin="0")) float Volume = .5f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sound", meta=(ClampMin="0.1")) float Pitch = 1.f;
    // 비워 두면 소리 에셋에 지정한 거리 감쇠를 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sound") TObjectPtr<USoundAttenuation> Attenuation;
    // 블렌드 중 양쪽 애니메이션에서 같은 노티파이가 와도 연속 재생되지 않게 한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sound", meta=(ClampMin="0")) float MinimumInterval = .08f;
};

// 피해 계산은 하지 않고 이미 확정된 전투 이벤트의 소리만 담당한다.
// Sounds에서 Footstep / HeavyFootstep / AttackGrunt / WeaponHit / KickHit /
// Roar / GrandRoar / Death / WallStun / GroundImpact / Shockwave / RockLanding을 설정한다.
UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHMonsterAudioComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHMonsterAudioComponent();
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Audio") TMap<FName,FWHMonsterSoundSetting> Sounds;
    // 실제 타격·착지처럼 서버가 결정하는 이벤트. 각 클라이언트에는 한 번씩만 전달한다.
    UFUNCTION(BlueprintCallable, Category="Monster|Audio")
    void PlayEvent(FName Event, FVector Location);
    static void Emit(AActor* Actor, FName Event, const FVector& Location);
    // 발 디딤·목소리 노티파이용. 각 화면에서 재생하며 서버 RPC로 다시 보내지 않는다.
    void PlayLocal(FName Event, const FVector& Location);
private:
    UFUNCTION(NetMulticast, Unreliable) void MulticastPlayEvent(FName Event, FVector Location);
    TMap<FName,double> LastPlayed;
};

// 에셋에는 이 노티파이 하나만 추가하고 실제 소리는 몬스터 BP에서 교체한다.
UCLASS(meta=(DisplayName="WH Monster Sound"))
class PROJECTWH_API UWHMonsterSoundNotify : public UAnimNotify
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Audio") FName Event = TEXT("Footstep");
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Audio") FName Socket;
    virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
};
