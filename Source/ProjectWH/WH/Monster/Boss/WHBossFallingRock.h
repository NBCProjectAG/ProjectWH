#pragma once

#include "CoreMinimal.h"
#include "WH/PCG/Environment/Rockfall/WHFallingRock.h"
#include "WHBossFallingRock.generated.h"

class UGeometryCollection;

// 보스방에서만 사용하는 낙석. 경고와 착지 피해는 기존 낙석을 그대로 사용한다.
// 착지 파괴형은 바닥에 닿을 때, 지형형은 착지 후 보스 공격을 받을 때 파괴한다.
UCLASS(Blueprintable)
class PROJECTWH_API AWHBossFallingRock : public AWHFallingRock
{
    GENERATED_BODY()
public:
    AWHBossFallingRock();
    virtual void Tick(float DeltaSeconds) override;
    virtual bool NotifyAttackHit(AActor* Attacker, const FVector& HitLocation, const FVector& AttackDirection) override;
    // 발구르기와 충격파는 피해가 실제 도달한 원/고리 안의 지형형 낙석만 부순다.
    static void BreakInWave(AActor* Boss, const FVector& Center, float InnerRadius, float OuterRadius);

    // 원본 메시별로 미리 쪼갠 Geometry Collection을 지정한다. 게임 중에는 메시를 새로 자르지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss Rock|Chaos")
    TMap<TObjectPtr<UStaticMesh>, TObjectPtr<UGeometryCollection>> FracturedMeshes;

    // 파편은 지면과만 부딪히는 연출이다. 플레이어를 밀거나 추가 피해를 주지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss Rock|Chaos", meta=(ClampMin="0.2", ClampMax="10"))
    float DebrisLifetime = 2.5f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Boss Rock|Chaos", meta=(ClampMin="0"))
    float DebrisImpulse = 250.f;

    // 에셋 준비용 함수. 복제한 메시를 일정한 개수로 잘라 저장할 Geometry Collection을 만든다.
    UFUNCTION(BlueprintCallable, Category="Monster|Boss Rock|Editor")
    static UGeometryCollection* CreateFracturedMesh(UStaticMesh* Mesh, const FString& AssetPath, int32 Pieces=14, int32 Seed=42);

protected:
    // 낙석 착지음. 공중에서 깨지거나 보스가 부술 때는 재생하지 않는다.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Monster|Audio")
    TObjectPtr<class UWHMonsterAudioComponent> MonsterAudio;
    virtual void BeginPlay() override;
    virtual void StartBehavior() override;
private:
    bool IsBossActor(AActor* Actor) const;
    bool BreakForBoss(const FVector& Direction);
    void HideIntactRock();
    UFUNCTION(NetMulticast, Reliable)
    void MulticastFracture(UGeometryCollection* Collection, FTransform Transform, FVector Direction);
    bool bBossBroken=false;
    bool bHasPreviousCenter=false;
    FVector PreviousCenter=FVector::ZeroVector;
};
