#include "WHChampionCombatComponent.h"
#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "Engine/World.h"

UWHChampionCombatComponent::UWHChampionCombatComponent()
{
	// 설정만 보관하고 행동 판단은 전투 태스크에서 처리
    PrimaryComponentTick.bCanEverTick = false;
    SetIsReplicatedByDefault(true);
    ChargeStompAnimation = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/WH/Monster/BP/Anima/Champion/Charge/AS_Champion_Stomp.AS_Champion_Stomp")));
    ChargeWallFallAnimation = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/WH/Monster/BP/Anima/Champion/Charge/AS_Champion_ChargeWallImpact.AS_Champion_ChargeWallImpact")));
    BattleEntranceAnimation = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(
        TEXT("/Game/WH/Monster/BP/Anima/Champion/Charge/AS_Champion_BattleEntrance_RM_Prototype.AS_Champion_BattleEntrance_RM_Prototype")));
}

FGameplayAbilitySpecHandle UWHChampionCombatComponent::GetApproachHandle(UAbilitySystemComponent* ASC)
{
	return GetOrGrant(ASC, ApproachAbilityClass);
}

FGameplayAbilitySpecHandle UWHChampionCombatComponent::GetChargeFollowupHandle(UAbilitySystemComponent* ASC)
{
	return GetOrGrant(ASC, ChargeFollowupAbilityClass);
}

FGameplayAbilitySpecHandle UWHChampionCombatComponent::GetOrGrant(UAbilitySystemComponent* ASC, TSubclassOf<UGameplayAbility> AbilityClass)
{
	if (!ASC || !GetOwner()->HasAuthority() || !AbilityClass) return {};
	if (const auto* Spec = ASC->FindAbilitySpecFromClass(AbilityClass)) return Spec->Handle;
	GrantedASC = ASC;
	const auto Handle = ASC->GiveAbility(FGameplayAbilitySpec(AbilityClass, 1));
	GrantedHandles.Add(Handle);
	return Handle;
}

void UWHChampionCombatComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (GrantedASC.IsValid() && GetOwner()->HasAuthority())
	{
		for (const auto Handle : GrantedHandles) GrantedASC->ClearAbility(Handle);
	}
	Super::EndPlay(Reason);
}

void UWHChampionCombatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UWHChampionCombatComponent, EntranceState);
}

void UWHChampionCombatComponent::BeginEntrance()
{
    if (!GetOwner()->HasAuthority()) return;
    auto* Animation = BattleEntranceAnimation.LoadSynchronous();
    if (!Animation) return;
    EntranceState.bPlaying = true;
    EntranceState.StartedAt = GetWorld()->GetTimeSeconds();
    EntranceEndsAt = EntranceState.StartedAt + Animation->GetPlayLength() / FMath::Max(.1f, EntrancePlayRate);
    OnRep_EntranceState();
    GetOwner()->ForceNetUpdate();
}

void UWHChampionCombatComponent::EndEntrance()
{
    if (!GetOwner()->HasAuthority() || !EntranceState.bPlaying) return;
    EntranceState.bPlaying = false;
    OnRep_EntranceState();
    GetOwner()->ForceNetUpdate();
}

void UWHChampionCombatComponent::UpdateEntrance()
{
    if (GetOwner()->HasAuthority() && EntranceState.bPlaying && GetWorld()->GetTimeSeconds() >= EntranceEndsAt)
        EndEntrance();
}

void UWHChampionCombatComponent::OnRep_EntranceState()
{
    auto* Character = Cast<ACharacter>(GetOwner());
    auto* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
    if (!Anim) return;
    if (EntranceMontage) Anim->Montage_Stop(.2f, EntranceMontage);
    EntranceMontage = nullptr;
    if (!EntranceState.bPlaying) return;
    auto* Animation = BattleEntranceAnimation.LoadSynchronous();
    if (!Animation) return;
    const auto* GameState = GetWorld()->GetGameState();
    const double Now = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    const float Position = FMath::Max(0., Now - EntranceState.StartedAt) * FMath::Max(.1f, EntrancePlayRate);
    if (Position >= Animation->GetPlayLength()) return;
    EntranceMontage = Anim->PlaySlotAnimationAsDynamicMontage(Animation, EntranceSlot, .2f, .2f,
        FMath::Max(.1f, EntrancePlayRate), 1, -1.f, Position);
}
