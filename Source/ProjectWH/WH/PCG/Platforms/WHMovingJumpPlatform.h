#pragma once

#include "CoreMinimal.h"
#include "WHJumpPlatformBase.h"
#include "WHMovingJumpPlatform.generated.h"

/** Moves between its placed position and a local offset, pausing at each end. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHMovingJumpPlatform : public AWHJumpPlatformBase
{
	GENERATED_BODY()

public:
	AWHMovingJumpPlatform();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void OnOperationStarted() override;
	virtual void OnOperationStopped() override;

	/** Offset in the platform's placed rotation (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Jump Platform|Movement")
	FVector TravelOffset = FVector(400.f, 0.f, 0.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Jump Platform|Movement", meta = (ClampMin = "1.0"))
	float MoveSpeed = 150.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Jump Platform|Movement", meta = (ClampMin = "0.0"))
	float EndPause = 0.5f;

private:
	UFUNCTION()
	void OnRep_MotionRunning();

	float GetServerTime() const;

	UPROPERTY(Replicated)
	FVector HomeLocation = FVector::ZeroVector;

	UPROPERTY(Replicated)
	FRotator HomeRotation = FRotator::ZeroRotator;

	UPROPERTY(Replicated)
	float MotionStartServerTime = 0.f;

	UPROPERTY(ReplicatedUsing = OnRep_MotionRunning)
	bool bMotionRunning = false;

	float TravelTime = 0.f;
	bool bHasHome = false;
	bool bBlockedPathReported = false;
};
