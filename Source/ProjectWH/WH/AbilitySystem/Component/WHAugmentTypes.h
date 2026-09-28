#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "WHAugmentTypes.generated.h"

class UGameplayEffect;

/** Stage1 starting element choice. Drives which per-element T1 rows get auto-applied to Skill1/Skill2. */
UENUM(BlueprintType)
enum class EWHElementType : uint8
{
	Fire,
	Ice,
	Lightning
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

	UPROPERTY(EditAnywhere, Category = "UI")
	FText DisplayName;

	UPROPERTY(EditAnywhere, Category = "UI")
	FText Description;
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
