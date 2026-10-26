#include "WHInfChallengeParticipantComponent.h"
#include "WHRoomInfChallengeComponent.h"
#include "WH/Interaction/WHLootComponent.h"
#include "WH/Monster/WHMonsterCharacterBase.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"

void UWHInfChallengeParticipantComponent::Initialize(UWHRoomInfChallengeComponent* InChallenge,int32 Wave)
{
	Challenge=InChallenge; WaveIndex=Wave;
	TInlineComponentArray<UWHLootComponent*> Loots(GetOwner());
	for (auto* Loot:Loots) Loot->SetLootSuppressed(true);
	ASC=UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
	const FGameplayTag Dead=FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead"),false);
	if (ASC.IsValid() && Dead.IsValid())
	{
		DeadHandle=ASC->RegisterGameplayTagEvent(Dead,EGameplayTagEventType::NewOrRemoved).AddUObject(this,&ThisClass::OnDeadTag);
		if (ASC->HasMatchingGameplayTag(Dead)) OnDeadTag(Dead,1);
	}
	GetOwner()->OnDestroyed.AddDynamic(this,&ThisClass::OnOwnerDestroyed);
}
void UWHInfChallengeParticipantComponent::OnDeadTag(FGameplayTag Tag,int32 Count)
{
	if (Count<=0 || bReported || !Challenge.IsValid()) return;
	bReported=true; Challenge->RecordMonsterDeath(GetOwner(),WaveIndex,true);
}
void UWHInfChallengeParticipantComponent::OnOwnerDestroyed(AActor* Actor)
{
	if (bReported || !Challenge.IsValid()) return;
	const auto* Monster=Cast<AWHMonsterCharacterBase>(Actor);
	bReported=true; Challenge->RecordMonsterDeath(Actor,WaveIndex,Monster && Monster->IsDead());
}
void UWHInfChallengeParticipantComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ASC.IsValid() && DeadHandle.IsValid())
		ASC->RegisterGameplayTagEvent(FGameplayTag::RequestGameplayTag(TEXT("State.Debuff.Dead")),EGameplayTagEventType::NewOrRemoved).Remove(DeadHandle);
	if (GetOwner()) GetOwner()->OnDestroyed.RemoveDynamic(this,&ThisClass::OnOwnerDestroyed);
	Super::EndPlay(Reason);
}
