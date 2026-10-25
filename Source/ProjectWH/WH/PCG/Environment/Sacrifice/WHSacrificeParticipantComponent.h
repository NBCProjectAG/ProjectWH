#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "WHSacrificeParticipantComponent.generated.h"
class UWHRoomSacrificeComponent;
class UAbilitySystemComponent;

/** Server-side death adapter; generic breakables can call ReportSacrificeEvent before destruction. */
UCLASS(ClassGroup=(WH), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHSacrificeParticipantComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UWHSacrificeParticipantComponent();
	void Initialize(UWHRoomSacrificeComponent* InRitual);
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ritual") void ReportSacrificeEvent();
	bool HasReportedDeath() const { return bReported; }
	UWHRoomSacrificeComponent* GetRitual() const { return Ritual.Get(); }
protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	void OnDeadTag(FGameplayTag Tag, int32 Count);
	UFUNCTION() void OnOwnerDestroyed(AActor* Actor);
	TWeakObjectPtr<UWHRoomSacrificeComponent> Ritual;
	TWeakObjectPtr<UAbilitySystemComponent> ASC;
	FDelegateHandle DeadHandle;
	bool bReported = false;
};
