//WHRoomLightEffectComponent.h

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayEffectTypes.h"
#include "GameplayTagContainer.h"
#include "WHRoomLightEffectComponent.generated.h"

class UAbilitySystemComponent;
class UGameplayEffect;
class UWHRoomComponent;

UENUM(BlueprintType)
enum class EWHLightOrbEffectTarget : uint8
{
    Player,
    Monster
};

UENUM(BlueprintType)
enum class EWHLightOrbEffectRegion : uint8
{
    Inside,
    Outside
};

/** 범위 조건을 만족하는 동안 적용할 효과 하나. */
USTRUCT(BlueprintType)
struct FWHLightOrbEffectRule
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    bool bEnabled = true;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    EWHLightOrbEffectTarget Target =
        EWHLightOrbEffectTarget::Player;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    EWHLightOrbEffectRegion Region =
        EWHLightOrbEffectRegion::Inside;

    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    TSubclassOf<UGameplayEffect> EffectClass;

    UPROPERTY(EditAnywhere, BlueprintReadOnly,
        meta = (ClampMin = "0.1"))
    float EffectLevel = 1.f;

    /** 효과에서 요구하는 태그별 수치를 전달한다. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly)
    TMap<FGameplayTag, float> SetByCallerMagnitudes;
};

/** 이 컴포넌트가 직접 적용한 효과만 기록한다. */
struct FWHLightOrbAppliedEffect
{
    int32 RuleIndex = INDEX_NONE;
    TWeakObjectPtr<UAbilitySystemComponent> Target;
    FActiveGameplayEffectHandle Handle;
};

UCLASS(ClassGroup = (WH),
    meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHRoomLightEffectComponent
    : public UActorComponent
{
    GENERATED_BODY()

public:
    UWHRoomLightEffectComponent();

    virtual void TickComponent(
        float DeltaTime,
        ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

protected:
    virtual void BeginPlay() override;

    virtual void EndPlay(
        const EEndPlayReason::Type EndPlayReason) override;

    UPROPERTY(EditAnywhere, Category = "WH|Light Effects")
    bool bEnabled = true;

    /** 실제 빛의 감쇠 반경과 별도로 설정하는 효과 반경. */
    UPROPERTY(EditAnywhere, Category = "WH|Light Effects",
        meta = (ClampMin = "1.0"))
    float EffectRadius = 500.f;

    /** 경계에서 효과가 반복 전환되는 것을 줄이는 여유 거리. */
    UPROPERTY(EditAnywhere, Category = "WH|Light Effects",
        meta = (ClampMin = "0.0"))
    float BoundaryMargin = 25.f;

    UPROPERTY(EditAnywhere, Category = "WH|Light Effects",
        meta = (ClampMin = "0.05"))
    float CheckInterval = 0.2f;

    /** 켜면 방 진행 중에만 효과를 적용한다. */
    UPROPERTY(EditAnywhere, Category = "WH|Light Effects")
    bool bOnlyWhileRoomActive = true;

    UPROPERTY(EditAnywhere, Category = "WH|Light Effects")
    bool bLogChanges = false;

    UPROPERTY(EditAnywhere, Category = "WH|Light Effects")
    TArray<FWHLightOrbEffectRule> EffectRules;

private:
    void UpdateEffects();
    void RemoveAllEffects();
    void HandleRoomStateChanged(UWHRoomComponent* Room);
    bool ValidateRule(int32 RuleIndex);

    TWeakObjectPtr<UWHRoomComponent> CachedRoom;

    TArray<FWHLightOrbAppliedEffect> ActiveEffects;

    TMap<TWeakObjectPtr<UAbilitySystemComponent>, bool>
        InsideStates;

    TSet<int32> ReportedInvalidRules;
};