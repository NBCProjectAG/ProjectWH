#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WH/PCG/Environment/Rockfall/WHAttackBreakable.h"
#include "WH/PCG/Environment/Breakables/WHBreakTypes.h"
#include "WHMonsterBreakableObstacle.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UWHBreakableComponent;

// 방 기믹 없이 배치만 해서 사용하는 파괴 장애물
// 돌진은 기존 공통 인터페이스로 파괴를 요청하고, 허용된 공격만 통과시킴
UCLASS(Blueprintable)
class PROJECTWH_API AWHMonsterBreakableObstacle : public AActor, public IWHAttackBreakable
{
    GENERATED_BODY()
public:
    AWHMonsterBreakableObstacle();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual bool NotifyAttackHit(AActor* Attacker, const FVector& HitLocation, const FVector& AttackDirection) override;

    // 기믹에서도 같은 조건 검사로 파괴 요청 가능. 실제 처리는 서버에서만 실행
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Monster|Obstacle")
    bool TryBreakByRequest(const FWHBreakRequestStruct& Request);

    // 필요할 때 기믹에서 복구. 복구 위치에 캐릭터가 있으면 끼이지 않도록 거부
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Monster|Obstacle")
    bool ResetObstacle();

    UFUNCTION(BlueprintPure, Category="Monster|Obstacle")
    bool IsBroken() const { return bBroken; }
protected:
    virtual void BeginPlay() override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Monster|Obstacle")
    TObjectPtr<UBoxComponent> ObstacleBounds;
    // 외형만 담당. 실제 막히는 크기는 아래 Half Extent로 통일
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Monster|Obstacle")
    TObjectPtr<UStaticMeshComponent> ObstacleMesh;
    // Allowed Sources에 허용할 공격 종류 지정. 비워 두면 부서지지 않음
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Monster|Obstacle")
    TObjectPtr<UWHBreakableComponent> Breakable;

    // 실제 크기의 절반(cm). 기본은 두께 100, 너비 400, 높이 250cm
    // 액터 원점은 바닥 중앙. 메시 크기도 이 충돌 범위에 맞춰 자동 조정
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Obstacle", meta=(ClampMin="5.0"))
    FVector HalfExtent = FVector(50.f,200.f,125.f);

    // 특정 몬스터만 부수게 할 때 지정. None이면 클래스 제한 없이 공통 파괴 조건만 검사
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Obstacle")
    TSubclassOf<AActor> AllowedBreakerClass;

    // 충돌은 즉시 해제. 파편·소리 등 추가 연출은 BP에서 이 이벤트에 연결
    // 서버 및 현재 접속한 클라이언트에서만 한 번 실행, 늦게 접속한 사람에게 재생하지 않음
    UFUNCTION(BlueprintImplementableEvent, Category="Monster|Obstacle")
    void ReceiveObstacleBroken(FVector HitLocation, FVector Direction);
private:
    void RefreshGeometry();
    UFUNCTION() void ApplyBrokenState();
    UFUNCTION(NetMulticast, Unreliable) void MulticastBreakVisual(FVector HitLocation, FVector Direction);
    UPROPERTY(ReplicatedUsing=ApplyBrokenState) bool bBroken = false;
};
