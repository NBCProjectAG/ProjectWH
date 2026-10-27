#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WHBreakableSpawnerLinkComponent.generated.h"

class AWHBreakableProp;
class UWHRoomMonsterSpawnerComponent;

USTRUCT(BlueprintType)
struct FWHBreakableSpawnerLinkStruct
{
	GENERATED_BODY()
	/** Child Actor Component on this room. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName PropComponentName;
	/** Stop only the named spawners belonging to the same room. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FName> SpawnerComponentNames;
};

/** Room-owned bindings; empty by default so other rooms choose their own objects and spawners. */
UCLASS(ClassGroup = (WH), meta = (BlueprintSpawnableComponent))
class PROJECTWH_API UWHBreakableSpawnerLinkComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UWHBreakableSpawnerLinkComponent();
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Breakable|Spawner")
	TArray<FWHBreakableSpawnerLinkStruct> Links;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void BindLinks();
	void StopLinkedSpawners(AWHBreakableProp* Prop);
	UFUNCTION() void HandleBroken(AWHBreakableProp* Prop);
	UFUNCTION() void HandleDestroyed(AActor* Prop);
	TMap<TWeakObjectPtr<AWHBreakableProp>, TArray<TWeakObjectPtr<UWHRoomMonsterSpawnerComponent>>> BoundLinks;
	FTimerHandle BindTimer;
};
