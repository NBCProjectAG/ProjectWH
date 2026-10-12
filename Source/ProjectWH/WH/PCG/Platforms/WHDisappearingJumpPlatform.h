#pragma once

#include "CoreMinimal.h"
#include "WHJumpPlatformBase.h"
#include "WHDisappearingJumpPlatform.generated.h"

/** Alternates mesh visibility and collision while its room is active. */
UCLASS(Blueprintable)
class PROJECTWH_API AWHDisappearingJumpPlatform : public AWHJumpPlatformBase
{
	GENERATED_BODY()

public:
	AWHDisappearingJumpPlatform();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void BeginPlay() override;
	virtual void OnOperationStarted() override;
	virtual void OnOperationStopped() override;
	virtual bool ShouldShowPlatform() const override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Jump Platform|Cycle", meta = (ClampMin = "0.1"))
	float VisibleDuration = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Jump Platform|Cycle", meta = (ClampMin = "0.1"))
	float HiddenDuration = 2.f;

	/** Keep this platform hidden for this many seconds when its room or switch activates it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "WH|Jump Platform|Cycle", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float InitialActivationDelay = 0.f;

private:
	UFUNCTION()
	void OnRep_PhaseVisible();

	void ChangePhase();
	void ScheduleNextPhase();

	UPROPERTY(ReplicatedUsing = OnRep_PhaseVisible)
	bool bPhaseVisible = true;

	FTimerHandle PhaseTimerHandle;
};
