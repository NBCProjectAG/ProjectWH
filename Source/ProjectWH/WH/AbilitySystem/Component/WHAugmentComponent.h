#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "GameplayEffectTypes.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "WHAugmentTypes.h"
#include "WHAugmentComponent.generated.h"

class UAbilitySystemComponent;
class UDataTable;
class UGameplayEffect;
class UWHGameplayAbility;
struct FStreamableHandle;
struct FWHRunSavePlayerStruct;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FWHOnAugmentOfferReceived, const TArray<FName>&, CandidateNodeIDs);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWHOnElementSelectionPrompted);

/** One tree's current behavior/visual override actor class. */
USTRUCT()
struct FWHTreeActorOverrideStruct
{
	GENERATED_BODY()

	UPROPERTY()
	FGameplayTag TreeTag;

	UPROPERTY()
	TSubclassOf<AActor> ActorClass;
};

/** 조합 증강으로 바뀐 스킬 칸 하나 (SkillTag = Ability.Skill1/2) */
USTRUCT()
struct FWHSlotAbilityStruct
{
	GENERATED_BODY()

	UPROPERTY()
	FGameplayTag SkillTag;

	UPROPERTY()
	TSubclassOf<UWHGameplayAbility> AbilityClass;
};

/**
 * Tracks selected augment nodes for the owning character and applies their effects.
 * See ProjectWH-Docs/gameplay/GAS_AUGMENT_SYSTEM.md for the design behind this.
 *
 * Lives on AWHCharacter (not PlayerState) per ADR-001: this project never destroys/respawns
 * the pawn on death (spectator mode instead), so the "pawn destroyed, state lost" concern
 * that normally justifies a PlayerState-owned component doesn't apply here.
 */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHAugmentComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWHAugmentComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/**
	 * Authoritative apply. Server-only — returns false immediately if called without authority.
	 * Client selection should go through the GMR "Message.Augment.Selected" channel (see OnAugmentSelectedMessage),
	 * which relays to the server via Server_TryApplyAugmentNode automatically.
	 */
	UFUNCTION(BlueprintCallable, Category = "WH|Augment")
	bool TryApplyAugmentNode(FName NodeID);

	/**
	 * 서버: 지금 고를 수 있는 노드 중 NumChoices개를 무작위로 뽑아 이번 후보로 정해 둔다 (화톳불 진입 시 전원).
	 * 클라에는 아직 안 보낸다 — 화톳불 상호작용 때 ServerShowPendingOffer로 보여준다.
	 * Server_TryApplyAugmentNode는 이 후보만 받는다.
	 */
	void ServerRollAugmentChoices(int32 NumChoices);

	/** 서버: 굴려 둔 후보를 본인 클라에 보낸다 (카드 열림). SelectEndTimeSeconds = 서버 시계 기준 마감 시각 */
	void ServerShowPendingOffer(float SelectEndTimeSeconds);

	/** 서버: 제시된 후보가 아직 선택되지 않고 남아 있는지 */
	bool HasPendingOffer() const { return PendingOfferNodeIDs.Num() > 0; }

	/** 서버: 선택 시간 초과 — 제시했던 후보 중 하나를 무작위로 강제 적용 (GAME_FLOW_ARCHITECTURE.md §4.4) */
	void ForceSelectRandomPendingOffer();

	/** Bind on the owning client to know when a new augment offer arrived (see ServerShowPendingOffer). */
	UPROPERTY(BlueprintAssignable, Category = "WH|Augment")
	FWHOnAugmentOfferReceived OnAugmentOfferReceived;

	/**
	 * Call when the augment pick popup opens so the candidate nodes' ActorOverrideClass assets
	 * are already loaded by the time the player clicks one (avoids a LoadSynchronous hitch).
	 * ServerRollAugmentChoices already does this for its own candidates; only call directly if
	 * you're driving the popup some other way.
	 */
	UFUNCTION(BlueprintCallable, Category = "WH|Augment")
	void PreloadCandidateNodes(const TArray<FName>& CandidateNodeIDs);

	/** Current behavior/visual override actor class for a tree, or nullptr if not yet unlocked. */
	UFUNCTION(BlueprintCallable, Category = "WH|Augment")
	TSubclassOf<AActor> GetActorOverride(FGameplayTag TreeTag) const;

	/** 조합 증강으로 SkillTag 칸에 들어간 어빌리티. 바뀐 적 없으면 nullptr (캐릭터 기본 스킬 그대로) */
	TSubclassOf<UWHGameplayAbility> GetSlotAbility(FGameplayTag SkillTag) const;

	/** 서버: 고른 강화 증강들이 이 투사체 클래스에 주는 변화의 합 */
	FWHProjectileModifierStruct GetProjectileModifier(const UClass* ProjectileClass) const;

	/** Server: whether NodeID has been applied this run. */
	bool HasAppliedNode(FName NodeID) const { return AppliedNodeIDs.Contains(NodeID); }

	/** Whether a node's prerequisite is met and its exclusive group isn't locked by another node. */
	UFUNCTION(BlueprintCallable, Category = "WH|Augment")
	bool IsNodeSelectable(FName NodeID) const;

	/**
	 * Stage1 empty-room element altar entry point. Call from the client (works from either side —
	 * applies directly under authority, otherwise relays via Server_SelectStartingElement).
	 * Applies "Skill1_{Element}Amplify_T1" and "Skill2_{Element}Persistent_T1" to this character.
	 */
	UFUNCTION(BlueprintCallable, Category = "WH|Augment")
	void RequestSelectStartingElement(EWHElementType Element);

	/** Server-only: tells the owning client's UI to open the Stage1 element selection prompt. */
	UFUNCTION(BlueprintCallable, Category = "WH|Augment")
	void PromptStartingElementSelection();

	/** Bind on the owning client's UI to know when to open the element selection prompt. */
	UPROPERTY(BlueprintAssignable, Category = "WH|Augment")
	FWHOnElementSelectionPrompted OnElementSelectionPrompted;

	/** 원소 선택이 자동으로 적용하는 첫 노드 (SkillIndex 1 = Skill1_{원소}Amplify_T1, 2 = Skill2_{원소}Persistent_T1) */
	static FName GetStartingNodeID(EWHElementType Element, int32 SkillIndex);

	/** 적용된 노드 중 SkillTag 줄(조합 노드 제외)의 가장 높은 티어. 없으면 0 */
	int32 GetAppliedSkillTier(FGameplayTag SkillTag) const;

	const UDataTable* GetAugmentTable() const { return AugmentTable; }

	/**
	 * 서버, 개발 도구 전용: 적용된 증강을 전부 걷어낸다 (트리 GE, 액터 오버라이드, 적용 목록, 배타 잠금, 후보).
	 * bClearElement면 원소 선택도 풀어 원소 태그·PlayerState 원소를 비운다.
	 * 판 기록(PlayerState 증강 이력)은 건드리지 않는다.
	 */
	void DevResetAugments(bool bClearElement);

	/** 서버, 개발 도구 전용: 원소 선택 + 노드 적용. 판 기록에 남기지 않는다 */
	void DevSelectElement(EWHElementType Element);
	bool DevApplyNode(FName NodeID);

	/**
	 * 서버: 런 중단 저장 불러오기. 원소를 고른 뒤 저장된 순서대로 노드를 다시 적용한다.
	 * 저장할 값(원소, 적용 순서)은 PlayerState에 있어 저장은 AWHPlayerState가 하고, 다시 적용하면서 PlayerState 이력도 다시 쌓인다.
	 */
	void LoadRunState(const FWHRunSavePlayerStruct& InState);

protected:
	/** Table of FWHAugmentNodeRow entries (RowName = NodeID) this character can select from. */
	UPROPERTY(EditDefaultsOnly, Category = "WH|Augment")
	TObjectPtr<UDataTable> AugmentTable;

private:
	/** GMR handler for the Message.Augment.Selected channel (client-local — relays to the server if not authority). */
	void OnAugmentSelectedMessage(FGameplayTag Channel, const FWHAugmentSelectedMessage& Message);

	/** Server RPC: the actual cross-network hop for a client's augment pick. */
	UFUNCTION(Server, Reliable)
	void Server_TryApplyAugmentNode(FName NodeID);

	/** Client RPC: delivers the server-chosen offer to the owning client's UI. */
	UFUNCTION(Client, Reliable)
	void Client_ReceiveAugmentOffer(const TArray<FName>& CandidateNodeIDs, float SelectEndTimeSeconds);

	/** Server RPC: the actual cross-network hop for a client's Stage1 element pick. */
	UFUNCTION(Server, Reliable)
	void Server_SelectStartingElement(EWHElementType Element);

	/** Client RPC: tells the owning client to open the element selection prompt. */
	UFUNCTION(Client, Reliable)
	void Client_PromptStartingElementSelection();

	const FWHAugmentNodeRow* FindRow(FName NodeID) const;

	/** 서버: SkillTag 칸의 어빌리티를 빼고 NewClass를 준다 (원래 것으로 되돌리기도 이걸로) */
	void SwapSlotAbility(FGameplayTag SkillTag, TSubclassOf<UWHGameplayAbility> NewClass);

	UPROPERTY()
	TObjectPtr<UAbilitySystemComponent> CachedASC;

	// Per-tree currently active GE handle + its class, so TryApplyAugmentNode knows whether to
	// relevel the existing effect or remove it and apply a different one.
	TMap<FGameplayTag, FActiveGameplayEffectHandle> ActiveTreeEffects;
	TMap<FGameplayTag, TSubclassOf<UGameplayEffect>> ActiveTreeEffectClasses;

	// Per-tree currently selected behavior/visual override. UPROPERTY so GC keeps the loaded
	// BP classes alive (the soft row refs don't, e.g. on a dedicated server). Replicated to the
	// owner so locally predicted abilities see it too (e.g. Skill2 sizes its aim circle to the field).
	UPROPERTY(Replicated)
	TArray<FWHTreeActorOverrideStruct> TreeActorOverrides;

	// 조합 증강으로 바뀐 칸. 본인 클라는 이걸 보고 입력에 맞는 어빌리티를 발동한다
	UPROPERTY(Replicated)
	TArray<FWHSlotAbilityStruct> SlotAbilities;

	// 서버: 칸을 처음 바꿀 때 빼낸 원래 어빌리티 (초기화 때 되돌림)
	UPROPERTY()
	TMap<FGameplayTag, TSubclassOf<UWHGameplayAbility>> OriginalSlotAbilities;

	TSet<FName> AppliedNodeIDs;
	TSet<FGameplayTag> LockedExclusiveGroups;

	// 원소 선택으로 자동 적용 중 — 기록에서 "고른 증강"으로 세지 않는다
	bool bApplyingStartingElement = false;

	// 개발 도구로 적용 중 — 판 기록에 아예 남기지 않는다
	bool bDevApplying = false;

	// Exact NodeIDs from the most recent ServerRollAugmentChoices call. Server_TryApplyAugmentNode
	// only accepts a pick from this set — closes off picking un-offered nodes from the client.
	TSet<FName> PendingOfferNodeIDs;

	// Kept alive while an augment pick popup is open; reset on the next PreloadCandidateNodes call.
	TArray<TSharedPtr<FStreamableHandle>> PendingPreloadHandles;

	FGameplayMessageListenerHandle AugmentSelectedListenerHandle;
};
