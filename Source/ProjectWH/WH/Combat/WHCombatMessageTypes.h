#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "WHCombatMessageTypes.generated.h"

/**
 * Message.Combat.HitDealt (서버 전용)
 * 플레이어가 몬스터에게 피해를 입혔다. UWHCharacterAttributeSet이 발행.
 */
USTRUCT(BlueprintType)
struct FWHHitDealtMessageStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	TObjectPtr<AActor> Attacker = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	TObjectPtr<AActor> Target = nullptr;

	/** 피해를 낸 능력의 태그 (Ability.Attack.Basic, Ability.Skill1 ...) */
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	FGameplayTagContainer SourceTags;

	/** 캐릭터가 직접 때림 (근접). false면 투사체·장판 같은 다른 액터가 때림 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	bool bDirect = false;
};

/**
 * Message.Combat.LockOnChanged (서버 전용)
 * UWHLockOnComponent의 서버 쪽 대상이 바뀌었다. Target이 null이면 락온 해제.
 */
USTRUCT(BlueprintType)
struct FWHLockOnChangedMessageStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	TObjectPtr<AActor> Owner = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	TObjectPtr<AActor> Target = nullptr;

	/** 휠로 실제 대상 전환: +1 오른쪽, -1 왼쪽. 최초 락온·자동 전환은 0. */
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	int32 SwitchDirection = 0;
};

/**
 * Message.Combat.MonsterDied (서버 전용)
 * 몬스터가 죽었다 (시체가 되는 순간). AWHMonsterCharacterBase가 발행.
 */
USTRUCT(BlueprintType)
struct FWHMonsterDiedMessageStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	TObjectPtr<AActor> Monster = nullptr;
};

/**
 * Message.Combat.Dashed (서버 전용)
 * 플레이어가 대쉬했다 (연속 대쉬는 한 번씩). UWHAbility_Dash가 발행.
 */
USTRUCT(BlueprintType)
struct FWHDashedMessageStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	TObjectPtr<AActor> Character = nullptr;
};

/**
 * Message.Combat.PerfectDodged (서버 전용)
 * 플레이어가 회피 중에 적 공격을 피했다 (퍼펙트 회피). UWHAbility_Dodge가 발행.
 */
USTRUCT(BlueprintType)
struct FWHPerfectDodgedMessageStruct
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	TObjectPtr<AActor> Character = nullptr;
};

/**
 * Message.Combat.Collapsed (서버 전용)
 * 별가루가 쌓인 적이 붕괴했다. AWHCosmicCollapse가 생길 때 발행.
 */
USTRUCT(BlueprintType)
struct FWHCollapsedMessageStruct
{
	GENERATED_BODY()

	/** 붕괴를 일으킨 플레이어 캐릭터 */
	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	TObjectPtr<AActor> Instigator = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	TObjectPtr<AActor> Target = nullptr;
};
