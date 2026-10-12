#pragma once

#include "CoreMinimal.h"
#include "WHJumpPlatformBase.h"
#include "WHRotatingJumpPlatform.generated.h"

/** Rotates the entire platform around its actor pivot. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHRotatingJumpPlatform : public AWHJumpPlatformBase
{
	GENERATED_BODY()

public:
	AWHRotatingJumpPlatform();
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void OnOperationStarted() override;
	virtual void OnOperationStopped() override;

	/** Local pitch/yaw/roll degrees per second. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Jump Platform|Rotation")
	FRotator RotationRate = FRotator(0.f, 30.f, 0.f);
};
