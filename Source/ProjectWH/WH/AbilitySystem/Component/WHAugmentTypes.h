#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "WHAugmentTypes.generated.h"

class UGameplayEffect;
class UTexture2D;
class UWHGameplayAbility;

/** Stage1 starting element choice. Drives which per-element T1 rows get auto-applied to Skill1/Skill2. */
UENUM(BlueprintType)
enum class EWHElementType : uint8
{
	Fire,
	Ice,
	Cosmic
};

/**
 * 강화 증강: 고르면 TargetClass 투사체가 생길 때마다 아래만큼 바뀐다 (같은 대상이 여러 개면 합친다).
 * 크기·폭발 단계는 프로젝트 설정 WH Combat의 표를 따른다.
 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHProjectileModifierStruct
{
	GENERATED_BODY()

	/** 이 클래스(와 그 자식 BP)의 투사체에만 적용 */
	UPROPERTY(EditAnywhere, Category = "Augment|Projectile")
	TSoftClassPtr<AActor> TargetClass;

	/** 크기 단계 + (보이는 크기·맞는 크기 같이) */
	UPROPERTY(EditAnywhere, Category = "Augment|Projectile")
	int32 SizeLevelDelta = 0;

	/** 폭발 범위 단계 + */
	UPROPERTY(EditAnywhere, Category = "Augment|Projectile")
	int32 ExplosionLevelDelta = 0;

	/** 갈라진 탄이 다시 갈라지는 횟수 + (갈라지는 투사체만) */
	UPROPERTY(EditAnywhere, Category = "Augment|Projectile")
	int32 SplitGenerationsDelta = 0;

	FWHProjectileModifierStruct& operator+=(const FWHProjectileModifierStruct& Other)
	{
		SizeLevelDelta += Other.SizeLevelDelta;
		ExplosionLevelDelta += Other.ExplosionLevelDelta;
		SplitGenerationsDelta += Other.SplitGenerationsDelta;
		return *this;
	}
};

/**
 * One row = one augment tree node. See ProjectWH-Docs/gameplay/GAS_AUGMENT_SYSTEM.md.
 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHAugmentNodeRow : public FTableRowBase
{
	GENERATED_BODY()

	/** Skill this node belongs to (Ability.Skill1, Ability.Skill2, Ability.Shared, ...) */
	UPROPERTY(EditAnywhere, Category = "Augment")
	FGameplayTag SkillTag;

	/** Tree identifier (Skill1.Tree.Amplify, Skill2.Tree.Persistent, Tree.Shared, ...) */
	UPROPERTY(EditAnywhere, Category = "Augment")
	FGameplayTag TreeTag;

	/** Tier within the tree (1, 2, 3...). Passed as the GameplayEffect Level. */
	UPROPERTY(EditAnywhere, Category = "Augment", meta = (ClampMin = "1"))
	int32 Tier = 1;

	/**
	 * Stat-scaling GE for this node. Duration Policy MUST be Infinite — Instant GEs die
	 * immediately, invalidating the handle SetActiveGameplayEffectLevel needs for re-tiering.
	 *
	 * If every tier in this tree grants the same set of behavior tags (or none), reuse one GE
	 * class across all tiers (component relevels it via SetActiveGameplayEffectLevel).
	 * If granted tags differ per tier, use a distinct GE class per tier (component removes the
	 * old handle and applies the new one) so each GE's own Target Tags stay accurate.
	 */
	UPROPERTY(EditAnywhere, Category = "Augment")
	TSubclassOf<UGameplayEffect> GameplayEffectClass;

	/** Actor class that replaces the ability's default behavior/visual for this tree. Empty = keep default. */
	UPROPERTY(EditAnywhere, Category = "Augment")
	TSoftClassPtr<AActor> ActorOverrideClass;

	/** If set, selecting this node locks every other node sharing this tag ("hold this line"). */
	UPROPERTY(EditAnywhere, Category = "Augment")
	FGameplayTag ExclusiveGroupTag;

	/** RowName of the node that must already be applied before this one can be selected. None = first tier. */
	UPROPERTY(EditAnywhere, Category = "Augment")
	FName PrerequisiteNodeID;

	/**
	 * 조합 증강 조건: 스킬1/스킬2 줄의 현재 티어가 정확히 이 값일 때만 고를 수 있다. 0 = 조건 없음.
	 * 둘 중 하나라도 0이 아니면 조합 노드로 본다 (티어 줄에는 끼지 않음).
	 */
	UPROPERTY(EditAnywhere, Category = "Augment|Combo", meta = (ClampMin = "0"))
	int32 RequiredSkill1Tier = 0;

	UPROPERTY(EditAnywhere, Category = "Augment|Combo", meta = (ClampMin = "0"))
	int32 RequiredSkill2Tier = 0;

	/**
	 * 조합 증강: 고르면 SkillTag 칸의 어빌리티가 통째로 이걸로 바뀐다. 비우면 칸은 그대로.
	 * 이 어빌리티도 SkillTag(Ability.Skill1/2)를 에셋 태그로 가져야 한다 (칸 찾기, 회피·피격 끊기, 계수).
	 */
	UPROPERTY(EditAnywhere, Category = "Augment|Combo")
	TSoftClassPtr<UWHGameplayAbility> ReplacementAbilityClass;

	/** 강화 증강: 고른 뒤 생기는 투사체를 바꾼다 (예: 성단탄 강화 = 본체 크기 +1, 작은 별 크기 +2, 한 번 더 갈라짐) */
	UPROPERTY(EditAnywhere, Category = "Augment|Upgrade")
	TArray<FWHProjectileModifierStruct> ProjectileModifiers;

	bool IsComboNode() const { return RequiredSkill1Tier > 0 || RequiredSkill2Tier > 0; }

	UPROPERTY(EditAnywhere, Category = "UI")
	FText DisplayName;

	UPROPERTY(EditAnywhere, Category = "UI")
	FText Description;

	/** 증강 선택 카드와 스킬창에 보일 스킬 아이콘. 비우면 카드는 그림 없이, 스킬창은 기본 아이콘 유지 */
	UPROPERTY(EditAnywhere, Category = "UI")
	TSoftObjectPtr<UTexture2D> Icon;
};

/** GMR payload broadcast on the Augment.Selected channel when a player picks a node. */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHAugmentSelectedMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Augment")
	FName NodeID;
};

/**
 * GMR payload: Message.Augment.OfferReceived / Message.Augment.ElementSelectionPrompted.
 * 둘 다 소유 클라이언트에서만 발행된다 (Client RPC 안에서 브로드캐스트).
 */
USTRUCT(BlueprintType)
struct PROJECTWH_API FWHAugmentOfferMessageStruct
{
	GENERATED_BODY()

	/** 증강 컴포넌트를 가진 캐릭터 */
	UPROPERTY(BlueprintReadOnly, Category = "Augment")
	TObjectPtr<AActor> Owner = nullptr;

	/** 제시된 후보 NodeID. ElementSelectionPrompted에서는 비어 있음. */
	UPROPERTY(BlueprintReadOnly, Category = "Augment")
	TArray<FName> CandidateNodeIDs;

	/** 선택 마감 시각 (서버 시계, GameState::GetServerWorldTimeSeconds 기준). 지나면 후보 중 무작위 적용. ElementSelectionPrompted에서는 -1. */
	UPROPERTY(BlueprintReadOnly, Category = "Augment")
	float SelectEndTimeSeconds = -1.0f;
};
