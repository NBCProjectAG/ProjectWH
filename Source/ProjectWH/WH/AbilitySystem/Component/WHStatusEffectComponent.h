#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ActiveGameplayEffectHandle.h"
#include "WH/AbilitySystem/Effect/WHStatusEffectUIData.h"
#include "WHStatusEffectComponent.generated.h"

class UAbilitySystemComponent;
class UTexture2D;
class UWHRelicComponent;
struct FActiveGameplayEffect;
struct FGameplayEffectSpec;

/** 체력바 위 아이콘 한 칸 */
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
 * 몬스터·캐릭터에 붙어서 체력바 위 아이콘 목록을 모두에게 복제한다.
 * 몬스터 ASC는 Minimal, 캐릭터는 Mixed라 GE 자체는 다른 클라이언트에 안 간다. 그래서 서버가
 * UWHStatusEffectUIData가 붙은 GE와 착용 유물만 골라 (아이콘, 스택, 시작 시각, 길이)로 줄여서 보낸다.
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
	void BroadcastChanged();

	UFUNCTION()
	void OnRep_StatusEffects();

	UPROPERTY(ReplicatedUsing = OnRep_StatusEffects)
	TArray<FWHStatusEffectStruct> StatusEffects;

	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystem;
	TWeakObjectPtr<UWHRelicComponent> Relics;
	TArray<FActiveGameplayEffectHandle> TrackedEffects;
	int32 ChangeVersion = 0;
};
