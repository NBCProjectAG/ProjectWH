#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Components/ActorComponent.h"
#include "WHInfVillageExitComponent.generated.h"

class AWHMonsterCharacterBase;
class UWHRoomInfChallengeComponent;
class UBrainComponent;

USTRUCT()
struct FWHInfEmergenceMotionStruct
{
	GENERATED_BODY()
	UPROPERTY() bool bStarted = false;
	UPROPERTY() bool bFinished = false;
	UPROPERTY() FVector Start = FVector::ZeroVector;
	UPROPERTY() FVector Mouth = FVector::ZeroVector;
	UPROPERTY() FVector End = FVector::ZeroVector;
	UPROPERTY() float ServerStart = 0.f;
	UPROPERTY() float Duration = .8f;
};

/** A replicated, short doorway movement. Normal monster movement/AI resumes outside the hut. */
UCLASS()
class PROJECTWH_API UWHInfVillageEmergenceComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UWHInfVillageEmergenceComponent();
	void Initialize(const FVector& Start, const FVector& Mouth, const FVector& End, float Duration);
	virtual void TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Fn) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	UFUNCTION(BlueprintPure, Category="WH|Inf|Village") bool IsEmerging() const { return Motion.bStarted && !Motion.bFinished; }
	FVector GetDestination() const { return Motion.End; }
protected:
	virtual void BeginPlay() override;
private:
	UFUNCTION() void OnRep_Motion();
	void StartLocal();
	void FinishLocal();
	bool TryFinish();
	UPROPERTY(ReplicatedUsing=OnRep_Motion) FWHInfEmergenceMotionStruct Motion;
	TWeakObjectPtr<UBrainComponent> PausedBrain;
	bool bLocalEmerging = false;
	bool bPausedByUs = false;
};

/** Place at the dark inner doorway; local +X points outwards. Counts on spawners are PER exit. */
UCLASS(ClassGroup=(WH), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHInfVillageExitComponent : public USceneComponent
{
	GENERATED_BODY()
public:
	UWHInfVillageExitComponent();
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Village", meta=(ClampMin="0.1")) float SpawnInterval = .25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Village", meta=(ClampMin="0.1")) float EmergenceDuration = .8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Village", meta=(ClampMin="0")) float MouthDistance = 95.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Inf|Village", meta=(ClampMin="100")) float ReleaseDistance = 260.f;
	/** Optional outside release zone on the same room. None preserves the village's forward search. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Spawn Entrance") FName ReleaseZoneComponentName = NAME_None;
	UFUNCTION(BlueprintPure, Category="WH|Inf|Village") int32 GetSpawnedCount() const { return SpawnSerial; }
	AWHMonsterCharacterBase* SpawnMonster(TSubclassOf<AWHMonsterCharacterBase> MonsterClass);
private:
	bool FindReleasePoint(const AWHMonsterCharacterBase* Defaults, FVector& Out) const;
	TArray<TWeakObjectPtr<UWHInfVillageEmergenceComponent>> Reservations;
	int32 SpawnSerial = 0;
};
