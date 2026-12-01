#pragma once

#include "WHRoomSpawnerChoice.h"
#include "WHRoomBell.generated.h"

class USoundAttenuation;
class USoundBase;

/** A room spawner choice with a synchronized bell-ringing animation. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHRoomBell : public AWHRoomSpawnerChoice
{
	GENERATED_BODY()

public:
	AWHRoomBell();

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;
	virtual float GetSpawnerStartDelay() const override { return 2.f; }
	virtual void OnChoiceUsed() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Bell")
	TObjectPtr<UStaticMeshComponent> BellBody;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Bell")
	TObjectPtr<UStaticMeshComponent> Clapper;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "WH|Bell")
	TObjectPtr<UStaticMeshComponent> Rope;

	/** 종을 울릴 때 종 위치에서 근처 모두에게 나는 소리 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Bell|Sound")
	TObjectPtr<USoundBase> RingSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WH|Bell|Sound")
	TObjectPtr<USoundAttenuation> RingSoundAttenuation;

private:
	UFUNCTION()
	void OnRep_RingStartTime();

	void UpdateRingPose();
	void PlayRingSound() const;
	double GetSynchronizedTime() const;

	UPROPERTY(ReplicatedUsing = OnRep_RingStartTime)
	double RingStartTime = -1.0;

	FQuat BellRestRotation = FQuat::Identity;
	FQuat ClapperRestRotation = FQuat::Identity;
	FQuat RopeRestRotation = FQuat::Identity;
	FVector RopeRestScale = FVector::OneVector;
};
