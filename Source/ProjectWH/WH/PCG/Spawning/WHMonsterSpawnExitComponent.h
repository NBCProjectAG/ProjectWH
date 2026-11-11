#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Components/ActorComponent.h"
#include "WHMonsterSpawnExitComponent.generated.h"

class AWHMonsterCharacterBase;
class UBrainComponent;

USTRUCT()
struct FWHSpawnEmergenceMotionStruct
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

/** A replicated, short doorway movement. Normal monster movement/AI resumes outside the spawn exit. */
UCLASS()
class PROJECTWH_API UWHMonsterSpawnEmergenceComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UWHMonsterSpawnEmergenceComponent();
	void Initialize(const FVector& Start, const FVector& Mouth, const FVector& End, float Duration);
	virtual void TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Fn) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	UFUNCTION(BlueprintPure, Category="WH|Spawn Exit") bool IsEmerging() const { return Motion.bStarted && !Motion.bFinished; }
	FVector GetDestination() const { return Motion.End; }
protected:
	virtual void BeginPlay() override;
private:
	UFUNCTION() void OnRep_Motion();
	void StartLocal();
	void FinishLocal();
	bool TryFinish();
	UPROPERTY(ReplicatedUsing=OnRep_Motion) FWHSpawnEmergenceMotionStruct Motion;
	TWeakObjectPtr<UBrainComponent> PausedBrain;
	bool bLocalEmerging = false;
	bool bPausedByUs = false;
};

/** Place at an inner doorway; local +X points outwards. */
UCLASS(ClassGroup=(WH), meta=(BlueprintSpawnableComponent))
class PROJECTWH_API UWHMonsterSpawnExitComponent : public USceneComponent
{
	GENERATED_BODY()
public:
	UWHMonsterSpawnExitComponent();
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Spawn Exit", meta=(ClampMin="0.1")) float SpawnInterval = .25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Spawn Exit", meta=(ClampMin="0.1")) float EmergenceDuration = .8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Spawn Exit", meta=(ClampMin="0")) float MouthDistance = 95.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Spawn Exit", meta=(ClampMin="100")) float ReleaseDistance = 260.f;
	/** Optional outside release zone on the same room. None uses a forward search. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WH|Spawn Exit") FName ReleaseZoneComponentName = NAME_None;
	UFUNCTION(BlueprintPure, Category="WH|Spawn Exit") int32 GetSpawnedCount() const { return SpawnSerial; }
	AWHMonsterCharacterBase* SpawnMonster(TSubclassOf<AWHMonsterCharacterBase> MonsterClass);
private:
	bool FindReleasePoint(const AWHMonsterCharacterBase* Defaults, FVector& Out) const;
	TArray<TWeakObjectPtr<UWHMonsterSpawnEmergenceComponent>> Reservations;
	int32 SpawnSerial = 0;
};
