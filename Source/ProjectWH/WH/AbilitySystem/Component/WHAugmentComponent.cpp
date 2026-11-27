#include "WHAugmentComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "GameplayEffect.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "ProjectWH.h"
#include "WH/Core/Message/WHMessageTags.h"
#include "WH/Core/WHPlayerState.h"
#include "WH/Core/WHGameState.h"
#include "WH/Core/SaveGame/WHRunSaveGame.h"
#include "WH/Tutorial/WHTutorialGameMode.h"
#include "WH/Tutorial/WHTutorialTypes.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "WH/AbilitySystem/Ability/WHGameplayAbility.h"

namespace
{
	/** 증강 난수: 판 시드 + 층 + 파티 자리. 앞 층에서 뭘 골랐든 이 층 이 자리의 난수 순서는 같다. */
	FRandomStream MakeAugmentStream(const AActor* Owner, const TCHAR* Domain)
	{
		const APawn* Pawn = Cast<APawn>(Owner);
		const AWHPlayerState* PS = Pawn ? Pawn->GetPlayerState<AWHPlayerState>() : nullptr;
		const AWHGameState* GS = Owner ? Owner->GetWorld()->GetGameState<AWHGameState>() : nullptr;
		if (!GS)
		{
			return FRandomStream(FMath::Rand());
		}
		return GS->MakeRunStream(Domain, GS->GetCurrentFloor(), PS ? PS->GetPartySlot() : 0);
	}

	const TCHAR* GetElementName(EWHElementType Element)
	{
		switch (Element)
		{
		case EWHElementType::Fire: return TEXT("Fire");
		case EWHElementType::Ice: return TEXT("Ice");
		case EWHElementType::Cosmic: return TEXT("Cosmic");
		default: return TEXT("Fire");
		}
	}
}

UWHAugmentComponent::UWHAugmentComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	// Replicated so the component can own Server/Client RPCs (Server_TryApplyAugmentNode,
	// Client_ReceiveAugmentOffer). Node/tier state itself isn't replicated as properties —
	// it lives implicitly in the GE effects the ASC already replicates, plus the server-picked
	// offer list sent to the owning client (see ServerRollAugmentChoices). Only the per-tree
	// actor overrides replicate (owner only, see TreeActorOverrides).
	SetIsReplicatedByDefault(true);
}

void UWHAugmentComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(UWHAugmentComponent, TreeActorOverrides, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UWHAugmentComponent, SlotAbilities, COND_OwnerOnly);
}

void UWHAugmentComponent::BeginPlay()
{
	Super::BeginPlay();

	if (IAbilitySystemInterface* ASI = Cast<IAbilitySystemInterface>(GetOwner()))
	{
		CachedASC = ASI->GetAbilitySystemComponent();
	}

	AugmentSelectedListenerHandle = UGameplayMessageSubsystem::Get(this).RegisterListener(
		WHMessageTags::Augment_Selected, this, &UWHAugmentComponent::OnAugmentSelectedMessage);
}

void UWHAugmentComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AugmentSelectedListenerHandle.IsValid() && GetWorld() && UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem::Get(this).UnregisterListener(AugmentSelectedListenerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void UWHAugmentComponent::OnAugmentSelectedMessage(FGameplayTag Channel, const FWHAugmentSelectedMessage& Message)
{
	// GMR is machine-local: this only fires on whichever machine the UI broadcast on. On a
	// listen-server host (or in PIE with authority) that's already the server, so apply directly;
	// otherwise this is a client and the pick has to cross the network via RPC.
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		// RPC와 같은 경로 (제시한 카드인지 확인 + 제시 목록 정리)
		Server_TryApplyAugmentNode_Implementation(Message.NodeID);
	}
	else
	{
		Server_TryApplyAugmentNode(Message.NodeID);
	}
}

void UWHAugmentComponent::Server_TryApplyAugmentNode_Implementation(FName NodeID)
{
	// Reject anything the server didn't actually offer (see ServerRollAugmentChoices) — including
	// when no offer is open at all, otherwise a client could apply any NodeID outside the bonfire.
	if (!PendingOfferNodeIDs.Contains(NodeID))
	{
		return;
	}

	if (TryApplyAugmentNode(NodeID))
	{
		PendingOfferNodeIDs.Reset();
		if (AWHTutorialGameMode* Tutorial = GetWorld()->GetAuthGameMode<AWHTutorialGameMode>())
		{
			Tutorial->ReportObjective(EWHTutorialObjectiveType::AugmentSelected);
		}
	}
}

const FWHAugmentNodeRow* UWHAugmentComponent::FindRow(FName NodeID) const
{
	if (!AugmentTable)
	{
		return nullptr;
	}
	return AugmentTable->FindRow<FWHAugmentNodeRow>(NodeID, TEXT("UWHAugmentComponent"));
}

bool UWHAugmentComponent::IsNodeSelectable(FName NodeID) const
{
	const FWHAugmentNodeRow* Row = FindRow(NodeID);
	if (!Row)
	{
		return false;
	}

	// Already-applied node's own group lock shouldn't block re-selecting it (idempotent no-op).
	if (Row->ExclusiveGroupTag.IsValid() && LockedExclusiveGroups.Contains(Row->ExclusiveGroupTag) && !AppliedNodeIDs.Contains(NodeID))
	{
		return false;
	}

	if (!Row->PrerequisiteNodeID.IsNone() && !AppliedNodeIDs.Contains(Row->PrerequisiteNodeID))
	{
		return false;
	}

	// 조합 증강으로 이미 교체된 칸: 그 칸의 티어 노드는 닫고, 다른 조합으로는 갈아탈 수 없다 (같은 조합의 강화판만 허용).
	// 열어 두면 교체된 스킬이 티어 노드를 고르는 순간 사라지거나 다른 조합이 덮어쓴다.
	if (!AppliedNodeIDs.Contains(NodeID))
	{
		for (const FName& AppliedID : AppliedNodeIDs)
		{
			const FWHAugmentNodeRow* Applied = FindRow(AppliedID);
			if (!Applied || Applied->ReplacementAbilityClass.IsNull() || Applied->SkillTag != Row->SkillTag)
			{
				continue;
			}
			if (!Row->IsComboNode())
			{
				return false;
			}
			if (!Row->ReplacementAbilityClass.IsNull() && Row->PrerequisiteNodeID != AppliedID)
			{
				return false;
			}
		}
	}

	// 조합 노드: 두 스킬 줄의 지금 티어가 조건과 정확히 같아야 한다
	if (Row->RequiredSkill1Tier > 0 && GetAppliedSkillTier(FGameplayTag::RequestGameplayTag(TEXT("Ability.Skill1"), false)) != Row->RequiredSkill1Tier)
	{
		return false;
	}
	if (Row->RequiredSkill2Tier > 0 && GetAppliedSkillTier(FGameplayTag::RequestGameplayTag(TEXT("Ability.Skill2"), false)) != Row->RequiredSkill2Tier)
	{
		return false;
	}

	return true;
}

FName UWHAugmentComponent::GetStartingNodeID(EWHElementType Element, int32 SkillIndex)
{
	return SkillIndex == 1
		? FName(*FString::Printf(TEXT("Skill1_%sAmplify_T1"), GetElementName(Element)))
		: FName(*FString::Printf(TEXT("Skill2_%sPersistent_T1"), GetElementName(Element)));
}

int32 UWHAugmentComponent::GetAppliedSkillTier(FGameplayTag SkillTag) const
{
	int32 Tier = 0;
	for (const FName& NodeID : AppliedNodeIDs)
	{
		const FWHAugmentNodeRow* Row = FindRow(NodeID);
		if (Row && !Row->IsComboNode() && Row->SkillTag == SkillTag)
		{
			Tier = FMath::Max(Tier, Row->Tier);
		}
	}
	return Tier;
}

bool UWHAugmentComponent::TryApplyAugmentNode(FName NodeID)
{
	// Server-authoritative: ApplyGameplayEffectSpecToSelf/SetActiveGameplayEffectLevel must run
	// on the server for the result to replicate correctly. Client callers should go through
	// the GMR channel (OnAugmentSelectedMessage), which relays via Server_TryApplyAugmentNode.
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return false;
	}

	const FWHAugmentNodeRow* Row = FindRow(NodeID);
	if (!Row || !CachedASC || !IsNodeSelectable(NodeID))
	{
		UE_LOG(LogProjectWHGAS, Warning, TEXT("TryApplyAugmentNode(%s) rejected on %s (Row=%d ASC=%d Selectable=%d)"),
			*NodeID.ToString(), *GetNameSafe(GetOwner()), Row != nullptr, CachedASC != nullptr, Row ? IsNodeSelectable(NodeID) : false);
		return false;
	}

	UE_LOG(LogProjectWHGAS, Log, TEXT("TryApplyAugmentNode(%s) applying on %s (Tree=%s Tier=%d)"),
		*NodeID.ToString(), *GetNameSafe(GetOwner()), *Row->TreeTag.ToString(), Row->Tier);

	// 1) Stat/behavior GE: relevel if the same GE class is already active for this tree,
	//    otherwise remove the old handle and apply the new class (its own Target Tags
	//    component then grants/replaces this tree's behavior tags automatically).
	if (Row->GameplayEffectClass)
	{
		const TSubclassOf<UGameplayEffect>* ExistingClass = ActiveTreeEffectClasses.Find(Row->TreeTag);
		if (ExistingClass && *ExistingClass == Row->GameplayEffectClass)
		{
			if (const FActiveGameplayEffectHandle* Handle = ActiveTreeEffects.Find(Row->TreeTag))
			{
				CachedASC->SetActiveGameplayEffectLevel(*Handle, Row->Tier);
			}
		}
		else
		{
			if (const FActiveGameplayEffectHandle* OldHandle = ActiveTreeEffects.Find(Row->TreeTag))
			{
				CachedASC->RemoveActiveGameplayEffect(*OldHandle);
			}

			const FGameplayEffectSpecHandle Spec = CachedASC->MakeOutgoingSpec(Row->GameplayEffectClass, static_cast<float>(Row->Tier), CachedASC->MakeEffectContext());
			if (Spec.IsValid())
			{
				ActiveTreeEffects.Add(Row->TreeTag, CachedASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get()));
				ActiveTreeEffectClasses.Add(Row->TreeTag, Row->GameplayEffectClass);
			}
		}
	}

	// 2) Behavior/visual override. Falls back to a synchronous load if the caller skipped
	//    PreloadCandidateNodes (should already be resident in the common path).
	if (!Row->ActorOverrideClass.IsNull())
	{
		UClass* OverrideClass = Row->ActorOverrideClass.Get();
		if (!OverrideClass)
		{
			OverrideClass = Row->ActorOverrideClass.LoadSynchronous();
		}
		FWHTreeActorOverrideStruct* Existing = TreeActorOverrides.FindByPredicate(
			[&Row](const FWHTreeActorOverrideStruct& Entry) { return Entry.TreeTag == Row->TreeTag; });
		if (Existing)
		{
			Existing->ActorClass = OverrideClass;
		}
		else
		{
			TreeActorOverrides.Add({ Row->TreeTag, OverrideClass });
		}
	}

	// 3) 조합 증강: 그 칸의 스킬을 통째로 교체
	if (!Row->ReplacementAbilityClass.IsNull())
	{
		TSubclassOf<UWHGameplayAbility> ReplacementClass = Row->ReplacementAbilityClass.Get();
		if (!ReplacementClass)
		{
			ReplacementClass = Row->ReplacementAbilityClass.LoadSynchronous();
		}
		SwapSlotAbility(Row->SkillTag, ReplacementClass);
	}

	// 4) Lock out the rest of this node's exclusive group ("hold this line").
	if (Row->ExclusiveGroupTag.IsValid())
	{
		LockedExclusiveGroups.Add(Row->ExclusiveGroupTag);
	}

	bool bAlreadyApplied = false;
	AppliedNodeIDs.Add(NodeID, &bAlreadyApplied);

	// 런 전체 선택 이력 (GAME_FLOW_ARCHITECTURE.md §4.5). 폰이 아니라 PlayerState에 쌓는다.
	if (!bAlreadyApplied)
	{
		const APawn* OwnerPawn = Cast<APawn>(GetOwner());
		if (AWHPlayerState* WHPlayerState = OwnerPawn ? OwnerPawn->GetPlayerState<AWHPlayerState>() : nullptr)
		{
			WHPlayerState->AddPickedAugment(NodeID, bApplyingStartingElement, bDevApplying);
		}
	}
	return true;
}

void UWHAugmentComponent::RequestSelectStartingElement(EWHElementType Element)
{
	// Same client-or-server pattern as OnAugmentSelectedMessage: apply directly under authority
	// (listen-server/PIE host), otherwise relay via the Server RPC.
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		Server_SelectStartingElement_Implementation(Element);
	}
	else
	{
		Server_SelectStartingElement(Element);
	}
}

void UWHAugmentComponent::Server_SelectStartingElement_Implementation(EWHElementType Element)
{
	const FString ElementName = GetElementName(Element);
	bApplyingStartingElement = true;
	TryApplyAugmentNode(GetStartingNodeID(Element, 1));
	TryApplyAugmentNode(GetStartingNodeID(Element, 2));
	bApplyingStartingElement = false;

	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (AWHPlayerState* WHPlayerState = OwnerPawn ? OwnerPawn->GetPlayerState<AWHPlayerState>() : nullptr)
	{
		WHPlayerState->SetStartingElement(FName(*ElementName));
	}

	// Gates Skill1/Skill2 activation (see UWHAbility_ProjectileSkill's ActivationRequiredTags) so
	// they can't be used before an element — and therefore their damage/behavior GEs — is chosen.
	if (CachedASC)
	{
		const FGameplayTag ElementSelectedTag = FGameplayTag::RequestGameplayTag(TEXT("State.Element.Selected"), false);
		if (ElementSelectedTag.IsValid())
		{
			CachedASC->SetLooseGameplayTagCount(ElementSelectedTag, 1, EGameplayTagReplicationState::TagOnly);
		}
	}
}

void UWHAugmentComponent::PromptStartingElementSelection()
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}
	Client_PromptStartingElementSelection();
}

void UWHAugmentComponent::Client_PromptStartingElementSelection_Implementation()
{
	OnElementSelectionPrompted.Broadcast();

	FWHAugmentOfferMessageStruct Message;
	Message.Owner = GetOwner();
	WHMessageTags::Broadcast(this, WHMessageTags::Augment_ElementSelectionPrompted, Message);
}

void UWHAugmentComponent::ServerRollAugmentChoices(int32 NumChoices)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !AugmentTable)
	{
		return;
	}

	TArray<FName> Selectable;
	for (const FName& RowName : AugmentTable->GetRowNames())
	{
		// IsNodeSelectable은 재적용(무시)을 허용하려고 이미 가진 노드도 통과시키므로, 후보에선 따로 뺀다
		if (IsNodeSelectable(RowName) && !AppliedNodeIDs.Contains(RowName))
		{
			Selectable.Add(RowName);
		}
	}

	// Fisher-Yates shuffle, then take the first NumChoices.
	FRandomStream Stream = MakeAugmentStream(GetOwner(), TEXT("AugmentOffer"));
	for (int32 i = Selectable.Num() - 1; i > 0; --i)
	{
		const int32 j = Stream.RandRange(0, i);
		Selectable.Swap(i, j);
	}
	if (Selectable.Num() > NumChoices)
	{
		Selectable.SetNum(NumChoices);
	}

	PendingOfferNodeIDs = TSet<FName>(Selectable);
	PreloadCandidateNodes(Selectable);

	FString CandidateNames;
	for (const FName& NodeID : Selectable)
	{
		CandidateNames += NodeID.ToString() + TEXT(" ");
	}
	UE_LOG(LogProjectWHGAS, Log, TEXT("ServerRollAugmentChoices: %s -> %s"), *GetNameSafe(GetOwner()), *CandidateNames);
}

void UWHAugmentComponent::ServerShowPendingOffer(float SelectEndTimeSeconds)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || PendingOfferNodeIDs.Num() == 0)
	{
		return;
	}
	Client_ReceiveAugmentOffer(PendingOfferNodeIDs.Array(), SelectEndTimeSeconds);
}

void UWHAugmentComponent::ForceSelectRandomPendingOffer()
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || PendingOfferNodeIDs.Num() == 0)
	{
		return;
	}

	const TArray<FName> Candidates = PendingOfferNodeIDs.Array();
	const FName PickedNodeID = Candidates[MakeAugmentStream(GetOwner(), TEXT("AugmentForcePick")).RandRange(0, Candidates.Num() - 1)];
	UE_LOG(LogProjectWHGAS, Log, TEXT("ForceSelectRandomPendingOffer: %s timed out, applying %s"), *GetNameSafe(GetOwner()), *PickedNodeID.ToString());

	// 정상 선택과 같은 경로 (Server_TryApplyAugmentNode의 검증/정리 포함)
	Server_TryApplyAugmentNode_Implementation(PickedNodeID);

	// 적용이 거부돼도(선택 불가 상태 등) 무한 대기하지 않도록 제시 목록은 비운다
	PendingOfferNodeIDs.Reset();
}

void UWHAugmentComponent::Client_ReceiveAugmentOffer_Implementation(const TArray<FName>& CandidateNodeIDs, float SelectEndTimeSeconds)
{
	PreloadCandidateNodes(CandidateNodeIDs);
	OnAugmentOfferReceived.Broadcast(CandidateNodeIDs);

	FWHAugmentOfferMessageStruct Message;
	Message.Owner = GetOwner();
	Message.CandidateNodeIDs = CandidateNodeIDs;
	Message.SelectEndTimeSeconds = SelectEndTimeSeconds;
	WHMessageTags::Broadcast(this, WHMessageTags::Augment_OfferReceived, Message);
}

void UWHAugmentComponent::PreloadCandidateNodes(const TArray<FName>& CandidateNodeIDs)
{
	PendingPreloadHandles.Reset();

	TArray<FSoftObjectPath> PathsToLoad;
	for (const FName& NodeID : CandidateNodeIDs)
	{
		if (const FWHAugmentNodeRow* Row = FindRow(NodeID))
		{
			if (!Row->ActorOverrideClass.IsNull())
			{
				PathsToLoad.Add(Row->ActorOverrideClass.ToSoftObjectPath());
			}
			if (!Row->ReplacementAbilityClass.IsNull())
			{
				PathsToLoad.Add(Row->ReplacementAbilityClass.ToSoftObjectPath());
			}
		}
	}

	if (PathsToLoad.Num() > 0)
	{
		PendingPreloadHandles.Add(UAssetManager::GetStreamableManager().RequestAsyncLoad(PathsToLoad));
	}
}

TSubclassOf<AActor> UWHAugmentComponent::GetActorOverride(FGameplayTag TreeTag) const
{
	const FWHTreeActorOverrideStruct* Entry = TreeActorOverrides.FindByPredicate(
		[&TreeTag](const FWHTreeActorOverrideStruct& Candidate) { return Candidate.TreeTag == TreeTag; });
	return Entry ? Entry->ActorClass : nullptr;
}

TSubclassOf<UWHGameplayAbility> UWHAugmentComponent::GetSlotAbility(FGameplayTag SkillTag) const
{
	const FWHSlotAbilityStruct* Entry = SlotAbilities.FindByPredicate(
		[&SkillTag](const FWHSlotAbilityStruct& Candidate) { return Candidate.SkillTag == SkillTag; });
	return Entry ? Entry->AbilityClass : nullptr;
}

FWHProjectileModifierStruct UWHAugmentComponent::GetProjectileModifier(const UClass* ProjectileClass) const
{
	FWHProjectileModifierStruct Total;
	if (!ProjectileClass)
	{
		return Total;
	}

	for (const FName& NodeID : AppliedNodeIDs)
	{
		const FWHAugmentNodeRow* Row = FindRow(NodeID);
		if (!Row)
		{
			continue;
		}
		for (const FWHProjectileModifierStruct& Modifier : Row->ProjectileModifiers)
		{
			// 생긴 투사체의 클래스는 이미 로드돼 있으니 Get()으로 충분하다 (아직 안 생긴 클래스면 해당 없음)
			const UClass* Target = Modifier.TargetClass.Get();
			if (Target && ProjectileClass->IsChildOf(Target))
			{
				Total += Modifier;
			}
		}
	}
	return Total;
}

void UWHAugmentComponent::SwapSlotAbility(FGameplayTag SkillTag, TSubclassOf<UWHGameplayAbility> NewClass)
{
	if (!CachedASC || !SkillTag.IsValid() || !NewClass)
	{
		return;
	}

	// 지금 그 칸에 있는 어빌리티 = SkillTag를 에셋 태그로 가진 것
	FGameplayAbilitySpecHandle OldHandle;
	TSubclassOf<UWHGameplayAbility> OldClass;
	for (const FGameplayAbilitySpec& Spec : CachedASC->GetActivatableAbilities())
	{
		if (Spec.Ability && Spec.Ability->GetAssetTags().HasTagExact(SkillTag))
		{
			OldHandle = Spec.Handle;
			OldClass = Spec.Ability->GetClass();
			break;
		}
	}
	if (OldClass == NewClass)
	{
		return;
	}
	if (OldClass && !OriginalSlotAbilities.Contains(SkillTag))
	{
		OriginalSlotAbilities.Add(SkillTag, OldClass);
	}

	if (OldHandle.IsValid())
	{
		CachedASC->ClearAbility(OldHandle);
	}
	CachedASC->GiveAbility(FGameplayAbilitySpec(NewClass, 1, INDEX_NONE, GetOwner()));

	// 원래 스킬로 돌아왔으면 교체 기록을 지운다 (입력이 캐릭터 기본 클래스를 쓰게)
	SlotAbilities.RemoveAll([&SkillTag](const FWHSlotAbilityStruct& Entry) { return Entry.SkillTag == SkillTag; });
	const TSubclassOf<UWHGameplayAbility>* Original = OriginalSlotAbilities.Find(SkillTag);
	if (!Original || *Original != NewClass)
	{
		SlotAbilities.Add({ SkillTag, NewClass });
	}

	UE_LOG(LogProjectWHGAS, Log, TEXT("SwapSlotAbility(%s): %s -> %s on %s"),
		*SkillTag.ToString(), *GetNameSafe(OldClass.Get()), *GetNameSafe(NewClass.Get()), *GetNameSafe(GetOwner()));
}

void UWHAugmentComponent::DevResetAugments(bool bClearElement)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	// 조합으로 바꾼 칸을 원래 스킬로 되돌린다
	for (const TPair<FGameplayTag, TSubclassOf<UWHGameplayAbility>>& Pair : OriginalSlotAbilities)
	{
		SwapSlotAbility(Pair.Key, Pair.Value);
	}
	OriginalSlotAbilities.Reset();
	SlotAbilities.Reset();

	if (CachedASC)
	{
		for (const TPair<FGameplayTag, FActiveGameplayEffectHandle>& Pair : ActiveTreeEffects)
		{
			CachedASC->RemoveActiveGameplayEffect(Pair.Value);
		}
	}
	ActiveTreeEffects.Reset();
	ActiveTreeEffectClasses.Reset();
	TreeActorOverrides.Reset();
	AppliedNodeIDs.Reset();
	LockedExclusiveGroups.Reset();
	PendingOfferNodeIDs.Reset();
	if (const APawn* ResetPawn = Cast<APawn>(GetOwner()))
	{
		if (AWHPlayerState* ResetState = ResetPawn->GetPlayerState<AWHPlayerState>())
		{
			ResetState->ClearSkillAugmentOrder();
		}
	}

	if (!bClearElement)
	{
		return;
	}

	if (CachedASC)
	{
		const FGameplayTag ElementSelectedTag = FGameplayTag::RequestGameplayTag(TEXT("State.Element.Selected"), false);
		if (ElementSelectedTag.IsValid())
		{
			CachedASC->SetLooseGameplayTagCount(ElementSelectedTag, 0, EGameplayTagReplicationState::TagOnly);
		}
	}
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (AWHPlayerState* WHPlayerState = OwnerPawn ? OwnerPawn->GetPlayerState<AWHPlayerState>() : nullptr)
	{
		WHPlayerState->SetStartingElement(NAME_None);
	}
}

void UWHAugmentComponent::DevSelectElement(EWHElementType Element)
{
	bDevApplying = true;
	Server_SelectStartingElement_Implementation(Element);
	bDevApplying = false;
}

bool UWHAugmentComponent::DevApplyNode(FName NodeID)
{
	bDevApplying = true;
	const bool bApplied = TryApplyAugmentNode(NodeID);
	bDevApplying = false;
	return bApplied;
}

void UWHAugmentComponent::LoadRunState(const FWHRunSavePlayerStruct& InState)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || InState.StartingElement.IsNone())
	{
		return;
	}

	const UEnum* ElementEnum = StaticEnum<EWHElementType>();
	for (int32 Index = 0; Index < ElementEnum->NumEnums() - 1; ++Index)
	{
		const EWHElementType Element = static_cast<EWHElementType>(ElementEnum->GetValueByIndex(Index));
		if (InState.StartingElement == GetElementName(Element))
		{
			Server_SelectStartingElement_Implementation(Element);
			break;
		}
	}

	// 시작 원소 노드는 위에서 이미 적용됐다. 패치로 사라졌거나 고를 수 없게 된 노드는 TryApplyAugmentNode가 거른다
	for (const FName NodeID : InState.PickedAugments)
	{
		if (!HasAppliedNode(NodeID))
		{
			TryApplyAugmentNode(NodeID);
		}
	}
}
