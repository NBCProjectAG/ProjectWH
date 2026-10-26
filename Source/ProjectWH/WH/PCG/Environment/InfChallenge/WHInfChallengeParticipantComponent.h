#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "WHInfChallengeParticipantComponent.generated.h"
class UWHRoomInfChallengeComponent;
class UAbilitySystemComponent;
UCLASS()
class PROJECTWH_API UWHInfChallengeParticipantComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	void Initialize(UWHRoomInfChallengeComponent* Challenge,int32 Wave);
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	void OnDeadTag(FGameplayTag Tag,int32 Count);
	UFUNCTION() void OnOwnerDestroyed(AActor* Owner);
	TWeakObjectPtr<UWHRoomInfChallengeComponent> Challenge;
	TWeakObjectPtr<UAbilitySystemComponent> ASC;
	FDelegateHandle DeadHandle;
	int32 WaveIndex=INDEX_NONE;
	bool bReported=false;
};
