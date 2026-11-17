#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WH/Monster/Poison/WHMonsterPoisonSettings.h"
#include "WHSpitterAcidCast.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UGameplayEffect;

USTRUCT(BlueprintType)
struct FWHSpitterAcidSettings
{
    GENERATED_BODY()
    FWHSpitterAcidSettings()
    {
        Poison.PoisonId = TEXT("SpitterAcid");
        Poison.DamageBasis = EWHMonsterPoisonDamageBasis::CurrentHealthPerTick;
        Poison.TickFraction = .05f;
        Poison.Duration = 5.f;
        Poison.Interval = 1.f;
        Poison.MaxStacks = 1;
    }
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Acid", meta=(DisplayName="비행 시간", ToolTip="발사 위치에서 조준 지점까지 액체가 날아가는 시간입니다. 길수록 피할 시간이 늘어납니다.", ClampMin="0.2", ClampMax="3", Units="s")) float FlightTime = 1.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Acid", meta=(DisplayName="포물선 높이", ToolTip="발사 위치와 조준 지점을 잇는 직선보다 포물선 중앙이 높아지는 거리입니다.", ClampMin="20", ClampMax="600", Units="cm")) float ArcHeight = 160.f;
    // Both AI attack-start range and projectile aiming range, measured horizontally in cm.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Acid", meta=(DisplayName="최대 사거리", ToolTip="몬스터와 대상 사이의 수평 거리 기준 공격 시작 사거리입니다. 액체 조준 거리에도 적용됩니다. 100cm는 1m입니다.", ClampMin="100", ClampMax="3000", Units="cm")) float MaxRange = 450.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Acid", meta=(DisplayName="액체 생성 간격", ToolTip="액체 덩어리를 새로 뱉는 간격입니다. 직접 피해의 적중 간격과는 별개입니다.", ClampMin="0.05", ClampMax="0.3", Units="s")) float EmissionInterval = .10f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Acid", meta=(DisplayName="액체 반지름", ToolTip="액체 줄기의 기본 굵기와 충돌 검사 반지름입니다.", ClampMin="2", ClampMax="30", Units="cm")) float StreamRadius = 9.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Acid", meta=(DisplayName="직접 피해 배율", ToolTip="직접 적중 피해에 적용하는 배율입니다. 고정 피해량이 아니며, 0으로 설정해도 산성독은 별도로 적용됩니다.", ClampMin="0")) float DamageMultiplier = 1.f;
    // Minimum interval between accepted contacts with the same target in this stream.
    // Missing the target never schedules damage; another packet must actually hit.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Acid", meta=(DisplayName="직접 적중 간격", ToolTip="한 번의 발사에서 같은 대상에게 직접 피해를 다시 줄 수 있는 최소 간격입니다. 시간이 지나도 액체가 다시 닿아야 피해를 줍니다. 독 피해 간격과는 별개입니다.", ClampMin="0.1", Units="s")) float HitInterval = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Acid", meta=(DisplayName="직접 피해 효과", ToolTip="직접 적중 시 적용하는 게임플레이 효과입니다. 기존 피해 계산을 사용합니다.")) TSubclassOf<UGameplayEffect> DamageEffect;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Acid|Poison", meta=(DisplayName="산성독 적용", ToolTip="액체 적중 시 아래 독 설정을 적용합니다. 회피 또는 무적 상태에는 새로 적용하지 않습니다.")) bool bApplyPoison = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Acid|Poison", meta=(DisplayName="산성독 설정", ToolTip="독의 종류, 지속 시간, 피해 간격과 피해량을 설정합니다. 같은 독에 다시 맞으면 지속시간이 갱신됩니다.", EditCondition="bApplyPoison")) FWHMonsterPoisonSettings Poison;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Acid", meta=(DisplayName="액체 재질", ToolTip="발사되는 액체와 적중 물방울에 사용하는 재질입니다.")) TObjectPtr<UMaterialInterface> LiquidMaterial;
};

USTRUCT()
struct FWHSpitterAcidPacket
{
    GENERATED_BODY()
    UPROPERTY() FVector Origin = FVector::ZeroVector;
    UPROPERTY() FVector Velocity = FVector::ZeroVector;
    UPROPERTY() double StartTime = 0.;
    UPROPERTY() bool bHit = false;
    UPROPERTY() FVector HitPoint = FVector::ZeroVector;
    UPROPERTY() double HitTime = 0.;
};

// Server swept ballistic stream. Repeated contacts are rate-limited per target.
UCLASS(Blueprintable)
class PROJECTWH_API AWHSpitterAcidCast : public AActor
{
    GENERATED_BODY()
public:
    AWHSpitterAcidCast();
    void Initialize(const FWHSpitterAcidSettings& InSettings, FVector Target);
    void AddPacket(FVector Mouth, FVector Aim);
    void FinishEmission();
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    static FVector EvaluateArc(FVector Origin, FVector Velocity, float Gravity, float Time);
    static FVector LaunchVelocity(FVector Origin, FVector Target, float FlightTime, float ArcHeight);
    UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Acid") FWHSpitterAcidSettings Settings;
    UPROPERTY(Replicated, VisibleAnywhere, BlueprintReadOnly, Category="Acid") FVector TargetPoint;
protected:
    virtual void BeginPlay() override;
private:
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> Liquid;
    UPROPERTY(Replicated) TArray<FWHSpitterAcidPacket> Packets;
    UPROPERTY(Replicated) bool bEmissionFinished = false;
    double CreatedAt = 0.;
    double PreviousServerTime = 0.;
    UPROPERTY() TObjectPtr<UMaterialInterface> AppliedMaterial;
    double ServerTime() const;
    float Gravity() const;
    void SimulateCollisions(double Now);
    void DrawLiquid(double Now);
    void ApplyImpact(const FHitResult& Hit);
    TMap<TWeakObjectPtr<AActor>, double> NextHitTimes;
};
