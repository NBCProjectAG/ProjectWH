#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHGhoulStalkComponent.generated.h"
class AAIController;
class UAnimMontage;
UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHGhoulStalkComponent : public UActorComponent
{
 GENERATED_BODY()
public:
 UWHGhoulStalkComponent();
 // 접근 태스크가 이동을 맡긴 동안만 true. 틈이 열리면 기존 근접 접근으로 넘긴다.
 bool UpdateStalk(AAIController* AI,AActor* Target);
 void StopStalk(AAIController* AI);
 UPROPERTY(EditDefaultsOnly,Category="Ghoul|Stalk") TObjectPtr<UAnimMontage> Left;
 UPROPERTY(EditDefaultsOnly,Category="Ghoul|Stalk") TObjectPtr<UAnimMontage> Right;
 UPROPERTY(EditDefaultsOnly,Category="Ghoul|Stalk",meta=(ClampMin="1")) int32 CrowdCount=2;
 UPROPERTY(EditDefaultsOnly,Category="Ghoul|Stalk",meta=(ClampMin="100",Units="cm")) float OrbitRadius=240.f;
private:
 UFUNCTION(NetMulticast,Reliable) void MulticastStalk(int32 Dir);
 double NextCheck=0,StartTime=0,RetryTime=0;
 int32 Side=0;
 TWeakObjectPtr<AActor> ObservedTarget;
};

