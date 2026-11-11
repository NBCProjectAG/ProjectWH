#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Subsystems/WorldSubsystem.h"
#include "WHDefenseTargetComponent.generated.h"

class UWHDefenseTargetComponent;
// 몬스터마다 모든 액터를 검색하지 않도록 등록 목록만 월드별로 관리한다.
UCLASS()
class PROJECTWH_API UWHDefenseTargetRegistry : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    TArray<TWeakObjectPtr<UWHDefenseTargetComponent>> Targets;
};

// 레벨팀이 만든 방어 액터 BP에 하나만 붙인다. Actor 기반 BP도 사용 가능하다.
// 활성화 시 WH.DefenseTarget 액터 태그를 붙이고, 해제·종료 시 제거한다.
// 체력, ASC, 피격, 파괴 처리는 만들지 않는다. 방어물 파괴 시 기존 BP에서 SetTargetEnabled(false)를 호출한다.
// 태그는 이 컴포넌트가 관리하므로 같은 이름의 태그를 수동으로 붙일 필요 없다.
UCLASS(ClassGroup=(Monster),meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHDefenseTargetComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWHDefenseTargetComponent();
    // 방 입장 후에만 유인하려면 기본 체크를 끄고, 방어전 시작 이벤트에서 켠다.
    UPROPERTY(EditAnywhere,BlueprintReadOnly,ReplicatedUsing=OnRep_TargetEnabled,Category="Monster|Defense Target")
    bool bTargetEnabled=true;
    // 이 거리 안의 일반 몬스터만 유인한다. 0이면 거리 제한이 없다. 보스 전용 AI에는 적용하지 않는다.
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Monster|Defense Target",meta=(ClampMin="0",Units="cm"))
    float AggroRadius=3000.f;
    UFUNCTION(BlueprintCallable,BlueprintAuthorityOnly,Category="Monster|Defense Target")
    void SetTargetEnabled(bool bEnabled);
    UFUNCTION(BlueprintPure,Category="Monster|Defense Target")
    bool IsAvailable() const;
    static UWHDefenseTargetComponent* Find(const AActor* Actor);
    // 현재 대상이 범위 안이면 유지하고, 없으면 가장 가까운 등록 대상을 고른다.
    static AActor* SelectTarget(const AActor* Monster,AActor* Current=nullptr);
    static const FName TargetTag;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    UFUNCTION() void OnRep_TargetEnabled();
    void UpdateTargetTag();
    TWeakObjectPtr<UWHDefenseTargetRegistry> RegisteredRegistry;
};
