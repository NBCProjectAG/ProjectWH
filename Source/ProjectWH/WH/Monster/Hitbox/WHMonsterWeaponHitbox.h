#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "WHMonsterWeaponHitbox.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FWHMonsterWeaponContact, const FHitResult&, Hit);

// 몬스터 무기·손·발 아래에 붙여 쓰는 공용 타격 상자
// 물리 충돌로 대상을 밀지 않으며, 서버에서 타격 구간의 이동 경로만 검사
// 피해량·팀 판정·경직 처리는 OnWeaponContact를 받는 공격 능력/BP에서 결정
UCLASS(ClassGroup=(Monster), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHMonsterWeaponHitbox : public UBoxComponent
{
    GENERATED_BODY()
public:
    UWHMonsterWeaponHitbox();
    // 에디터에서 손·발 본 부착 정보를 SCS 노드에 저장한다. 런타임에서는 실행하지 않는다.
    UFUNCTION(BlueprintCallable, Category="Monster|Hitbox|Editor")
    static bool SetBlueprintSocket(class UBlueprint* Blueprint,FName ComponentName,FName SocketName);

    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

    // 공격 능력이 시작될 때 호출. 아직 타격 판정은 열리지 않음
    UFUNCTION(BlueprintCallable, Category="Monster|Hitbox")
    void BeginAttack();

    // 정상 종료·취소·사망 시 반드시 호출. 남은 노티파이가 판정을 다시 열지 못하게 함
    UFUNCTION(BlueprintCallable, Category="Monster|Hitbox")
    void EndAttack();

    // 실제 베기 시작 시 호출. 매 구간마다 접촉 목록을 초기화하므로 연격의 다음 타격도 가능
    UFUNCTION(BlueprintCallable, Category="Monster|Hitbox")
    void OpenWindow();

    UFUNCTION(BlueprintCallable, Category="Monster|Hitbox")
    void CloseWindow();

    // 한 타격 구간에서 같은 액터에게 한 번만 발생. 피해 계산은 이 컴포넌트에서 하지 않음
    UPROPERTY(BlueprintAssignable, Category="Monster|Hitbox")
    FWHMonsterWeaponContact OnWeaponContact;

    FSimpleMulticastDelegate OnWindowFinished;

    // 기본은 플레이어 Pawn만 검사. 끄면 다른 Pawn도 전달하므로 수신 쪽에서 아군을 제외해야 함
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Hitbox")
    bool bOnlyPlayerTargets = true;

    // 노티파이에서 지정한 이름과 맞는 상자만 활성화. 양손 무기 등의 판정을 분리할 때 사용
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster|Hitbox")
    FName HitboxId = TEXT("Weapon");

    // 플레이 테스트 중 실제 판정 상자를 녹색으로 표시
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Monster|Hitbox")
    bool bDrawHitbox = false;

    UFUNCTION(BlueprintPure, Category="Monster|Hitbox")
    bool IsHitWindowOpen() const { return bWindowOpen; }

    // 0이면 구간당 한 번. 돌진 능력에서만 양수로 지정하며 EndAttack 때 초기화된다.
    float RepeatHitInterval = 0.f;
private:
    TMap<TWeakObjectPtr<AActor>,double> LastContactTimes;
    double WindowElapsed = 0.;
    friend class FWHMonsterWeaponHitboxTest;
    TSet<TWeakObjectPtr<AActor>> HitActors;
    FTransform PreviousTransform;
    bool bAttackActive = false;
    bool bWindowOpen = false;
    bool bHasPreviousTransform = false;
};
