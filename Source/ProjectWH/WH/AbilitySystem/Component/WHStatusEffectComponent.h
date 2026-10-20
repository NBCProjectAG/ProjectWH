#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ActiveGameplayEffectHandle.h"
#include "WH/AbilitySystem/Effect/WHStatusEffectUIData.h"
#include "WHStatusEffectComponent.generated.h"

class UAbilitySystemComponent;
class UGameplayEffect;
class UTexture2D;
class UWHRelicComponent;
struct FActiveGameplayEffect;
struct FGameplayEffectSpec;

/** 서버가 복제하는 걸린 효과 하나: GE면 Effect, 착용 유물이면 RelicId. 아이콘은 안 담는다 (클라가 찾는다) */
USTRUCT()
struct FWHStatusEffectSourceStruct
{
	GENERATED_BODY()

	UPROPERTY()
	TSubclassOf<UGameplayEffect> Effect;

	UPROPERTY()
	FName RelicId;

	/** GE: 스택형이면 스택 수 (아니면 0). 유물: 남은 횟수 (무제한이면 0) */
	UPROPERTY()
	int32 StackCount = 0;

	UPROPERTY()
	float StartServerTime = 0.f;

	UPROPERTY()
	float Duration = 0.f;

	bool operator==(const FWHStatusEffectSourceStruct& Other) const
	{
		return Effect == Other.Effect && RelicId == Other.RelicId && StackCount == Other.StackCount
			&& StartServerTime == Other.StartServerTime && Duration == Other.Duration;
	}
};

/** 체력바 위 아이콘 한 칸 (클라가 만든 표시용) */
USTRUCT(BlueprintType)
struct FWHStatusEffectStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "WH|Status")
	TSoftObjectPtr<UTexture2D> Icon;

	UPROPERTY(BlueprintReadOnly, Category = "WH|Status")
	EWHStatusEffectType Type = EWHStatusEffectType::Buff;

	/** 0이면 숫자를 안 띄운다 (스택형 GE의 2 이상 스택 수, 횟수 제한 유물의 남은 횟수) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Status")
	int32 StackCount = 0;

	/** 서버 시계 기준 시작 시각 */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Status")
	float StartServerTime = 0.f;

	/** 0이면 무한 (게이지 없음) */
	UPROPERTY(BlueprintReadOnly, Category = "WH|Status")
	float Duration = 0.f;

	bool operator==(const FWHStatusEffectStruct& Other) const
	{
		return Icon == Other.Icon && Type == Other.Type && StackCount == Other.StackCount
			&& StartServerTime == Other.StartServerTime && Duration == Other.Duration;
	}
};

/**
 * 몬스터·캐릭터에 붙어서 체력바 위 아이콘 목록을 만든다.
 * 몬스터 ASC는 Minimal, 캐릭터는 Mixed라 GE 자체는 다른 클라이언트에 안 간다. 그래서 서버가
 * 걸린 GE와 착용 유물을 (GE 클래스 또는 유물 ID, 스택, 시작 시각, 길이)로 줄여 모두에게 복제하고,
 * 아이콘은 클라가 GE의 UWHStatusEffectUIData / 아이템 정의에서 찾는다 (UI 데이터는 서버에 안 불린다).
 * 스킬·아이템 코드는 이 컴포넌트를 몰라도 된다.
 */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHStatusEffectComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHStatusEffectComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 서버: 착용 유물도 아이콘으로 띄운다 (플레이어 캐릭터가 빙의될 때) */
	void SetRelicSource(UWHRelicComponent* InRelics);

	/** 클라: 아이콘을 다시 찾는다 (유물 아이콘에 필요한 PlayerState가 늦게 도착했을 때) */
	void RefreshDisplay();

	const TArray<FWHStatusEffectStruct>& GetStatusEffects() const { return StatusEffects; }

	/** 목록이 바뀔 때마다 1씩 오른다 (이미 tick 도는 적 체력바가 바뀐 것만 다시 그리게) */
	int32 GetChangeVersion() const { return ChangeVersion; }

	FSimpleMulticastDelegate OnStatusEffectsChanged;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleEffectAdded(UAbilitySystemComponent* Target, const FGameplayEffectSpec& Spec, FActiveGameplayEffectHandle Handle);
	void HandleEffectRemoved(const FActiveGameplayEffect& Effect);
	void HandleStackChanged(FActiveGameplayEffectHandle Handle, int32 NewCount, int32 OldCount);
	void HandleTimeChanged(FActiveGameplayEffectHandle Handle, float NewStartTime, float NewDuration);

	UFUNCTION()
	void HandleRelicsChanged();

	void TrackEffect(FActiveGameplayEffectHandle Handle);
	void Rebuild();

	UFUNCTION()
	void OnRep_Sources();

	UPROPERTY(ReplicatedUsing = OnRep_Sources)
	TArray<FWHStatusEffectSourceStruct> Sources;

	TArray<FWHStatusEffectStruct> StatusEffects;

	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystem;
	TWeakObjectPtr<UWHRelicComponent> Relics;
	TArray<FActiveGameplayEffectHandle> TrackedEffects;
	int32 ChangeVersion = 0;
};
